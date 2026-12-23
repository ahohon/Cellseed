#include "cellseed/spu_printf_event.hpp"
#include <algorithm>
#include <cassert>
#include <new>
#include <cstring>

namespace cellseed {
namespace {
constexpr std::uint32_t sync_data=0x00600000u,send_irq=0x21a00f03u,
    send_status_rdch=0x01a00e83u,send_status_branch=0x21000103u;
constexpr std::uint64_t spu_user_event_key=0xffffffff53505501ull;
constexpr std::uint32_t printf_command=0x01000000u;
constexpr unsigned slot_size=16;
constexpr std::uint32_t be_word(std::span<const std::uint8_t> bytes,unsigned offset) noexcept {
    std::uint32_t word=0;
    for(unsigned n=0;n<4;++n)word=word*256u+bytes[offset+n];
    return word;
}
bool exact_word(Memory& local,std::uint32_t pc,std::uint32_t expected) noexcept {
    std::uint32_t actual=0;
    return local.fetch32(pc,actual)&&actual==expected;
}
// Independent narrow formatter: only ASCII literals, %% and exact
// %d / %02d / %08x scalar conversions. No host printf/format string, no
// pointer reads from format or arguments except the checked LS record.
bool format_owned(std::span<const std::uint8_t> arguments,
                  std::span<const std::uint8_t> format,
                  std::span<std::uint8_t> out,unsigned& length) noexcept {
    unsigned used=0,slot=1;
    auto put=[&](std::uint8_t byte){if(used>=out.size())return false;out[used++]=byte;return true;};
    for(unsigned pos=0;pos<format.size();){
        const auto c=format[pos++];
        if(c!='%'){
            if((c<0x20||c>0x7e)&&c!='\n')return false;
            if(!put(c))return false;
            continue;
        }
        if(pos<format.size()&&format[pos]=='%'){
            ++pos;if(!put('%'))return false;continue;
        }
        if(slot>=16||pos>=format.size())return false;
        std::uint8_t width=0,conv=0;
        if(format[pos]=='d'){conv='d';++pos;}
        else{
            if(format.size()-pos<3||format[pos]!='0')return false;
            width=format[pos+1];conv=format[pos+2];pos+=3;
        }
        const auto raw=be_word(arguments,slot_size*slot++);
        if(width=='8'&&conv=='x'){
            constexpr std::string_view digits="0123456789abcdef";
            for(unsigned n=0;n<8;++n)
                if(!put(static_cast<std::uint8_t>(digits[(raw>>(28u-4u*n))&15u])))return false;
        }else if((width==0||width=='2')&&conv=='d'){
            // Interpret the 32-bit value in two's complement without signed
            // conversion overflow, including the minimum signed integer.
            const bool negative=(raw&0x80000000u)!=0;
            auto magnitude=negative?std::uint32_t{0}-raw:raw;
            std::array<std::uint8_t,10> reversed{};
            unsigned digits=0;
            do{reversed[digits++]=static_cast<std::uint8_t>('0'+magnitude%10u);magnitude/=10u;}while(magnitude);
            if(negative&&!put('-'))return false;
            if(width=='2'&&digits+unsigned(negative)<2&&!put('0'))return false;
            while(digits)if(!put(reversed[--digits]))return false;
        }else return false;
    }
    length=used;
    return true;
}
} // namespace

std::string_view name(SpuPrintfEventStatus status) noexcept {
    switch(status){
    case SpuPrintfEventStatus::captured:return "captured";
    case SpuPrintfEventStatus::accepted:return "accepted";
    case SpuPrintfEventStatus::dispatched:return "dispatched";
    case SpuPrintfEventStatus::bad_attachment:return "bad-attachment";
    case SpuPrintfEventStatus::busy:return "busy";
    case SpuPrintfEventStatus::no_event:return "no-event";
    case SpuPrintfEventStatus::wrong_phase:return "wrong-phase";
    case SpuPrintfEventStatus::mailbox_state:return "mailbox-state";
    case SpuPrintfEventStatus::bad_port:return "bad-port";
    case SpuPrintfEventStatus::bad_ls_span:return "bad-ls-span";
    case SpuPrintfEventStatus::unsupported_format:return "unsupported-format";
    case SpuPrintfEventStatus::no_capacity:return "no-capacity";
    case SpuPrintfEventStatus::no_cumulative_capacity:return "no-cumulative-capacity";
    case SpuPrintfEventStatus::record_changed:return "record-changed";
    }
    return "unknown";
}

SpuPrintfEventHost::SpuPrintfEventHost(Spu& spu,MfcChannels& channels,OwnedSpuPrintfAttachment attachment,
                                       SpuPrintfSinkProfile sink) noexcept
    : spu_(spu),channels_(channels),attachment_(attachment),
      sink_capacity_(sink==SpuPrintfSinkProfile::extended_256k||sink==SpuPrintfSinkProfile::drainable_256k_1m||sink==SpuPrintfSinkProfile::drainable_256k_2m||sink==SpuPrintfSinkProfile::drainable_256k_4m?max_sink_limit_:
                     sink==SpuPrintfSinkProfile::extended_64k?medium_sink_limit_:default_sink_limit_),
      drain_enabled_(sink==SpuPrintfSinkProfile::drainable_256k_1m||sink==SpuPrintfSinkProfile::drainable_256k_2m||sink==SpuPrintfSinkProfile::drainable_256k_4m),
      cumulative_capacity_(sink==SpuPrintfSinkProfile::drainable_256k_4m?largest_cumulative_limit_:sink==SpuPrintfSinkProfile::drainable_256k_2m?larger_cumulative_limit_:drain_enabled_?max_cumulative_limit_:sink_capacity_),
      output_(new(std::nothrow) std::uint8_t[sink_capacity_]) {
    if(attachment_fields_valid()&&!channels_.printf_event_owner_)
        channels_.printf_event_owner_=this;
}
SpuPrintfEventHost::~SpuPrintfEventHost(){
    // Release only this attachment. An abandoned pending guest is not
    // silently completed; no destructor-generated mailbox response.
    if(channels_.printf_event_owner_==this)channels_.printf_event_owner_=nullptr;
}
bool SpuPrintfEventHost::attachment_fields_valid() const noexcept {
    return output_&&attachment_.thread_id&&attachment_.queue_id&&attachment_.port==1&&
           channels_.owns_spu(spu_)&&spu_.local.size()==Spu::local_size&&
           channels_.inbound_capacity()&&channels_.outbound_capacity()&&
           channels_.interrupt_outbound_capacity();
}
bool SpuPrintfEventHost::attachment_valid() const noexcept {
    return channels_.printf_event_owner_==this&&attachment_fields_valid();
}
SpuPrintfEventStatus SpuPrintfEventHost::capture_arguments() noexcept {
    using S=SpuPrintfEventStatus;
    if(!attachment_valid())return S::bad_attachment;
    if(pending_||captured_)return S::busy;
    // The genuine assembly first writes ordinary data, then DSYNC,
    // interrupt word, status RDCH, branch on error, result RDCH.
    // Our synchronous DSYNC requires explicit ordinary drain first.
    const auto pc=spu_.pc;
    if((pc&3u)||pc>Spu::local_size-20||!exact_word(spu_.local,pc,sync_data)||
       !exact_word(spu_.local,pc+4,send_irq)||!exact_word(spu_.local,pc+8,send_status_rdch)||
       !exact_word(spu_.local,pc+12,send_status_branch)||
       !exact_word(spu_.local,pc+16,send_status_rdch))return S::wrong_phase;
    const auto ordinary=channels_.host_peek_outbound();
    const auto irq=channels_.host_class2_mailbox_state();
    if(channels_.inbound_count()!=0||channels_.outbound_count()!=1||
       channels_.interrupt_outbound_count()!=0||!ordinary||!irq||irq->status||channels_.fault())
        return S::mailbox_state;
    // The next WRCH30 reads r3. Validate its intended command now,
    // and independently validate the actual queued word at enqueue.
    if(spu_.gpr[3][0]!=printf_command)return S::bad_port;
    // The pinned ABI saves r4..r19 (16 quadwords) immediately below
    // the aligned current stack pointer. Restrict the owned profile to
    // that complete contiguous region, no address wrap.
    const auto base=*ordinary,sp=spu_.gpr[1][0];
    if((base&15u)||base>Spu::local_size-argument_bytes_||sp!=base+argument_bytes_||
       !spu_.local.covers(base,argument_bytes_))return S::bad_ls_span;
    std::array<std::uint8_t,argument_bytes_> record{};
    for(unsigned i=0;i<record.size();++i)record[i]=static_cast<std::uint8_t>(spu_.local.read(base+i,1));
    const auto fmt=be_word(record,0);
    std::array<std::uint8_t,format_limit_> text{};
    unsigned size=0;
    // Read a bounded guest-local NUL-terminated format only.
    for(;;){
        if(size>=text.size()||fmt>=Spu::local_size||size>=Spu::local_size-fmt||
           !spu_.local.covers(fmt+size,1))return S::bad_ls_span;
        text[size]=static_cast<std::uint8_t>(spu_.local.read(fmt+size,1));
        if(!text[size])break;
        ++size;
    }
    std::array<std::uint8_t,stage_limit_> staged{};
    unsigned length=0;
    if(!format_owned(record,std::span(text).first(size),staged,length))return S::unsupported_format;
    // Reserve room for both secure-send status and actual handler result.
    // No queue/host/output mutation until all input, ownership, capacity
    // and formatter checks have completed.
    if(*channels_.inbound_capacity()<2||length>sink_capacity_-output_size_)return S::no_capacity;
    if(length>cumulative_capacity_-produced_size_)return S::no_cumulative_capacity;

    // First host action: acknowledge the real ordinary word so DSYNC
    // can finish. No event, output or response yet; all validation
    // occurred before drain. Caller must explicitly resume guest.
    const auto drained=channels_.host_read_outbound();
    assert(drained==ordinary);(void)drained;
    argument_=base;format_=fmt;wait_pc_=pc+8;format_size_=size+1;stage_size_=length;
    argument_snapshot_=record;format_snapshot_=text;stage_=staged;captured_=true;
    return S::captured;
}
bool SpuPrintfEventHost::record_unchanged() const noexcept {
    if(!spu_.local.covers(argument_,argument_bytes_)||!spu_.local.covers(format_,format_size_))
        return false;
    for(unsigned i=0;i<argument_snapshot_.size();++i)
        if(spu_.local.read(argument_+i,1)!=argument_snapshot_[i])return false;
    for(unsigned i=0;i<format_size_;++i)
        if(spu_.local.read(format_+i,1)!=format_snapshot_[i])return false;
    return true;
}
SpuPrintfEventStatus SpuPrintfEventHost::accept_event() noexcept {
    using S=SpuPrintfEventStatus;
    if(!attachment_valid())return S::bad_attachment;
    if(pending_)return S::busy;
    if(!captured_)return S::no_event;
    if(spu_.pc!=wait_pc_||!exact_word(spu_.local,wait_pc_,send_status_rdch)||
       !exact_word(spu_.local,wait_pc_+4,send_status_branch)||
       !exact_word(spu_.local,wait_pc_+8,send_status_rdch))return S::wrong_phase;
    const auto interrupt=channels_.host_peek_interrupt_outbound();
    const auto irq=channels_.host_class2_mailbox_state();
    if(channels_.outbound_count()!=0||channels_.inbound_count()!=0||
       channels_.interrupt_outbound_count()!=1||!interrupt||!irq||!irq->status||
       !irq->mask||!irq->request_issued||!irq->request_count||channels_.fault())
        return S::mailbox_state;
    if(*interrupt!=printf_command)return S::bad_port;
    if(spu_.gpr[1][0]!=argument_+argument_bytes_||!record_unchanged())return S::record_changed;
    if(*channels_.inbound_capacity()<2||stage_size_>sink_capacity_-output_size_)return S::no_capacity;
    if(stage_size_>cumulative_capacity_-produced_size_)return S::no_cumulative_capacity;
    // Second host action: privileged drain and W1C, then real owned
    // queue enqueue. No automatic consumer or printf result.
    const auto interrupted=channels_.host_read_interrupt_outbound();
    const bool acknowledged=channels_.host_write_class2_mailbox_status(true);
    assert(interrupted==interrupt&&acknowledged);(void)interrupted;(void)acknowledged;
    pending_=OwnedSpuPrintfEvent{spu_user_event_key,attachment_.thread_id,
                                std::uint64_t{attachment_.port}<<32,argument_,attachment_.queue_id};
    captured_=false;
    const auto status=channels_.host_write_inbound(0);
    assert(status==InboundWriteStatus::accepted);(void)status;
    return S::accepted;
}

SpuPrintfEventStatus SpuPrintfEventHost::dispatch_event() noexcept {
    using S=SpuPrintfEventStatus;
    if(!attachment_valid())return S::bad_attachment;
    if(!pending_)return S::no_event;
    // Caller explicitly runs the actual guest through the successful
    // first RDCH and branch to the second waiting RDCH. No implicit
    // host producer or automatic execution.
    if(spu_.pc!=wait_pc_+8||!exact_word(spu_.local,spu_.pc,send_status_rdch)||
       channels_.fault()||channels_.inbound_count()!=0)return S::wrong_phase;
    if(pending_->data_1!=attachment_.thread_id||pending_->queue_id!=attachment_.queue_id||
       !record_unchanged())return S::record_changed;
    if(stage_size_>sink_capacity_-output_size_||*channels_.inbound_capacity()<1)return S::no_capacity;
    if(stage_size_>cumulative_capacity_-produced_size_)return S::no_cumulative_capacity;
    // Fixed-capacity copy cannot fail. Handler return is exact produced
    // byte count, not the format length or a guessed success response.
    const auto status=channels_.host_write_inbound(stage_size_);
    assert(status==InboundWriteStatus::accepted);(void)status;
    std::copy_n(stage_.begin(),stage_size_,output_.get()+output_size_);
    output_size_+=stage_size_;produced_size_+=stage_size_;pending_.reset();
    return S::dispatched;
}
SpuPrintfDrainResult SpuPrintfEventHost::drain_committed(std::span<std::uint8_t> destination) noexcept {
    using D=SpuPrintfDrainStatus;
    if(!attachment_valid())return {D::bad_attachment,0};
    if(!drain_enabled_)return {D::not_enabled,0};
    if(captured_||pending_)return {D::busy,0};
    const auto irq=channels_.host_class2_mailbox_state();
    // Caller may drain only at a completely settled boundary. In particular
    // the guest must consume the actual return word before any drain.
    if(channels_.inbound_count()!=0||channels_.outbound_count()!=0||
       channels_.interrupt_outbound_count()!=0||!irq||irq->status||channels_.fault())
        return {D::mailbox_state,0};
    if(!output_size_)return {D::empty,0};
    if(destination.size()<output_size_)return {D::no_capacity,0};
    const auto count=output_size_;
    // memmove provides defined behavior even for a caller-supplied overlap.
    // No guest address is used; only the trusted explicit span is written.
    std::memmove(destination.data(),output_.get(),count);
    output_size_=0; // cumulative produced_size_ is deliberately unchanged
    return {D::drained,count};
}
} // namespace cellseed
