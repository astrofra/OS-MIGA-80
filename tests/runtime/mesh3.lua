function main(): void
  local id:u8=mesh("cube")
  layer(PLANAR)
  view3(212.0,0.5,8.0)
  pos3(-1.0,0.25,4.0)
  rot3(0.125,-0.5,0.75)
  light3(-0.2,0.3,-0.7)
  draw3(id,WIRE)
  draw3(mesh("cornell"),FLAT)
  flip3()
end
