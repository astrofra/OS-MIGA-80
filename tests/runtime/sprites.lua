function main(): void
local i:i32=0; local mirrored:bool=true
layer(PLANAR); cls(5); flip(); cls(0)
tri(-9,-5,265,0,0,260,5); tri(0,260,265,0,256,256,6)
tri(16,0,256,80,16,220,15); tri(7,70,249,80,128,255,0); flip()
pset(44,55,8); flip(); tri(9,8,31,8,9,20,3); flip()
line(9,31,40,31,11); flip(); print("A",42,20,15); flip()
layer(PIXEL); pset(18,9,13)
sset(0,0,9); sset(1,1,7); sset(15,15,12)
sset(7,7,5); sset(127,127,11)
layer(OBJECTS); spr(0,18,9); flip()
spr(0,29,30,2,2); flip()
flip()
layer(PIXEL); cls(0); layer(OBJECTS)
spr(0,155,95); flip(); spr(0,190,131); flip()
spr(0,128,100); cls(0)
pal(sget(0,0),14); palt(7,true)
spr(0,0,0); spr(255,248,248)
spr(0,-14,40,2,2,mirrored,false)
spr(0,33,-15,2,2,false,true)
spr(0,252,11,2,2)
spr(0,47,251,2,2,true,true)
spr(0,96,55,4,4)
pal(9,8); palt(7,false)
while i<16 do
  spr(0,64+i,80+i,2,2)
  i=i+1
end
flip()
end
