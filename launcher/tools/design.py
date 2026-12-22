"""One fixed layout shared by the Win32 renderer and this labeled mockup."""
from pathlib import Path
import json
from PIL import Image, ImageDraw, ImageFont
R=Path(__file__).resolve().parents[1]
W,H=1080,670
s=[]
def add(op,*a): s.append((op,*a))
bg="#111621"; side="#171d2a"; panel="#1d2535"; body="#eef2ff"; soft="#aebad0"; teal="#73efd2"; line="#364459"; lilac="#aea4ff"; black="#101522"
def rect(x,y,w,h,c): add("rect",x,y,w,h,c)
def box(x,y,w,h,c,r=12): add("box",x,y,w,h,c,r)
def txt(x,y,text,size,color=body,font="r"): add("txt",x,y,text,size,color,font)
def ln(x,y,X,Y,c,n=1): add("line",x,y,X,Y,c,n)
rect(0,0,W,H,bg); rect(0,0,234,H,side); rect(233,0,1,H,line)
box(24,30,44,44,teal,12)
for i in range(3): ln(34,44+i*6,52-i*2,44+i*6,black,3)
ln(52,44,57,38,black,3)
txt(78,30,"Cellseed",25,body,"b");txt(80,61,"EMULATOR LAB",10,soft,"m")
txt(24,127,"ДИАГНОСТИКА",11,soft,"b")
items=[("Процессор PPU","PPU"),("Ядро SPU","SPU"),("Обмен данными","MFC"),("Планировщик","SCH"),("Графика RSX","RSX")]
for i,(label,tag) in enumerate(items):
    y=154+i*56
    add("nav",17,y,200,45,i)
txt(24,438,"ПРОФИЛЬ HOMEBREW",10,soft,"b");txt(25,585,"СОВМЕСТИМОСТЬ",10,soft,"b");txt(25,609,"God of War III",15,body,"b");txt(25,634,"Пока не поддерживается",12,"#f2be88")
txt(268,30,"ЛАБОРАТОРИЯ ЭМУЛЯЦИИ",11,teal,"b"); txt(268,55,"Главное меню",33,body,"b")
box(935,40,113,28,panel,14);txt(951,46,"WINDOWS x64",11,soft,"m")
box(266,116,782,232,panel,16); txt(290,139,"ДЕМО  /  @TAG",12,teal,"m")
txt(288,173,"@TITLE",31,body,"b");txt(290,225,"@DESC1",15,soft);txt(290,249,"@DESC2",15,soft)
add("run",290,286,200,39)
# 3D layered processor motif using a deterministic polyline grid; no stock image.
cx,cy=923,195
def pt(x,y,z=0): return (round(cx+(x-y)*10), round(cy+(x+y)*4-z))
for z,col in [(0,"#405571"),(13,"#5b688c"),(26,teal)]:
    for (a,b) in [((-6,-6),(6,-6)),((6,-6),(6,6)),((6,6),(-6,6)),((-6,6),(-6,-6))]:
        ln(*pt(*a,z),*pt(*b,z),col,2)
for k in [-4,-2,0,2,4]:
    ln(*pt(k,-6,26),*pt(k,6,26),"#386766",1);ln(*pt(-6,k,26),*pt(6,k,26),"#386766",1)
for k in [-3,-1,1,3]:
    ln(*pt(6,k),*pt(8,k),"#627d92",2);ln(*pt(k,6),*pt(k,8),"#627d92",2)
txt(849,296,"C E L L   /   0 1",12,"#a4b7c8","m")
txt(266,379,"Журнал запуска",22,body,"b");txt(267,413,"Результат программы: stdout, stderr и код завершения",14,soft)
box(266,449,782,163,"#0d121c",12); txt(287,468,"STDOUT + STDERR",11, "#8d9db3","m");ln(286,494,1027,494,"#293447")
txt(287,516,"@OUTPUT",14,"#d1dded","m")
txt(267,636,"CELLSEED 0.29   /   ПРОТОТИП",10,soft,"m"); txt(767,633,"Синтетические демо  ·  не игровой FPS",12,soft)
vals={"@TITLE":"Интерпретатор PPU","@TAG":"PPU","@DESC1":"Выполняет короткую программу PowerPC64","@DESC2":"и выводит значения гостевых регистров.","@OUTPUT":"Выберите демо и нажмите «Запустить»."}
# X2 antialias for visual preview; mockup footer is outside the actual client area.
scale=2; im=Image.new("RGB",(W*scale,(H+44)*scale),bg); d=ImageDraw.Draw(im); S=lambda n:round(n*scale)
fonts={"r":"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf","b":"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf","m":"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"}
def drawtext(x,y,t,z,c,f):
    for k,v in vals.items():t=t.replace(k,v)
    d.text((S(x),S(y)),t,fill=c,font=ImageFont.truetype(fonts[f],S(z)),anchor="lt")
def fill(x,y,w,h,c,r=0):
    d.rounded_rectangle((S(x),S(y),S(x+w)-1,S(y+h)-1),radius=S(r),fill=c)
def draw(op,*a):
    if op in ("rect","box"):fill(*a)
    elif op=="txt":drawtext(*a)
    elif op=="line": x,y,X,Y,c,n=a;d.line((S(x),S(y),S(X),S(Y)),fill=c,width=S(n))
    elif op=="nav":
        x,y,w,h,i=a;sel=i==0
        if sel: fill(x,y,w,h,"#253e42",8);fill(x,y+12,3,21,teal,1)
        drawtext(x+12,y+15,items[i][1],11,teal if sel else "#8c9bb3","m");drawtext(x+53,y+14,items[i][0],13,body if sel else soft,"b" if sel else "r")
    elif op=="run":
        x,y,w,h=a;fill(x,y,w,h,teal,7);d.polygon([(S(x+18),S(y+13)),(S(x+18),S(y+26)),(S(x+29),S(y+19))], fill=black);drawtext(x+42,y+10,"Запустить демо",15,black,"b")
for a in s:draw(*a)
fill(0,H,W,44,"#242b39");drawtext(24,H+15,"МАКЕТ ИНТЕРФЕЙСА   /   НЕ СКРИНШОТ WINDOWS",12,"#d4ddeb","m")
im.resize((W,H+44),Image.Resampling.LANCZOS).save(R/"Cellseed-menu-mockup.png")
def cv(p):
    if isinstance(p,str):return "L"+json.dumps(p,ensure_ascii=False)
    return str(p)
(R/"src"/"scene.inc").write_text("\n".join(f"{a[0]}("+",".join(map(cv,a[1:]))+");" for a in s)+"\n")
