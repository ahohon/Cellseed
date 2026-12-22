#pragma once
#include <array>
#include <string>
#include <string_view>
struct Demo {
 const wchar_t *nav,*tag,*title,*desc1,*desc2,*exe,*args;
};
inline constexpr std::array<Demo,5> demos = {{
 {L"Процессор PPU", L"PPU", L"Интерпретатор PPU", L"Выполняет короткую программу PowerPC64", L"и выводит значения гостевых регистров.",L"cellseed.exe", L"--demo-ppu"},
 {L"Ядро SPU",L"SPU",L"Векторное ядро SPU", L"Выполняет тестовую SIMD-программу",L"и показывает результат четырёх полос.",L"cellseed.exe",L"--demo-spu"},
 {L"Обмен данными",L"MFC",L"Обмен через MFC",L"Проверяет передачу данных между памятью",L"и локальным хранилищем SPU.",L"cellseed.exe",L"--demo-mfc"},
 {L"Планировщик",L"SCH",L"Планировщик",L"Поочерёдно исполняет PPU и SPU",L"с тестовым квантом в три инструкции.",L"cellseed.exe",L"--demo-sched 3"},
 {L"Графика RSX",L"RSX",L"Графика RSX",L"Читает тестовые команды и вершины,",L"проверяет растеризацию треугольника.",L"rsx-draw.exe",L"synthetic-fifo.bin synthetic-positions.bin"}
}};
inline constexpr bool valid_id(int id){return id>=0 && id<static_cast<int>(demos.size());}
inline std::wstring fixed_command(std::wstring_view path,int id){
 if(!valid_id(id)||path.empty()||path.find(L'"')!=path.npos)return {};
 return std::wstring(L"\"")+std::wstring(path)+L"\" "+demos[id].args;
}
