-- ORBYS / POD, Tokyo Demo Fest 2016
-- MIGA-80 study, one pass through the bundled MOD.
function main(): void
  local t:fix=0.0; local s:fix=0.0; local c:fix=0.0
  local u:fix=0.0; local w:fix=0.0; local x:fix=0.0
  local y:fix=0.0; local z:fix=0.0; local r:fix=0.0
  local i:i32=0; local j:i32=0; local a:i32=0
  local b:i32=0; local p:i32=128; local q:i32=128
  local h:i32=0; local row:i32=0; local k:u8=1
  local ink:u8=9; local cue:i32=64

  layer(PLANAR)
  music_play("SYS:mods/93_10_12_A_SYNTH_1.mod")
  while t<60.7 do
    row=music_position()
    -- Route the first pattern through the square tunnel.
    if row<64 then row=512 else end
    if row<256 then
      -- Paint the mountains at row 64, go dark at row 192.
      if row>=cue then
        layer(PLANAR); cls(0)
        if row<192 then
          j=85; k=1
          while i<255 do
            pset(i,54+i32(cos(fix(i*i/4)*0.357)*50.0),8)
            i=i+4
          end
          while k<15 do
            i=0
            while i<7 do
              line(0,j,255,j,k)
              j=j+1; i=i+1
            end
            line(0,j-2,255,j-2,k-1)
            k=k+1
          end
          i=0
          while i<280 do
            h=169-i32(11.0*sin(fix(i)*0.3))
            tri(i-36,192,i,h,i+35,192,2)
            tri(i-27,192,i,h,i-5,181,8)
            tri(i-35,194,i,387-h,i+35,194,1)
            i=i+29
          end
          cue=192
        else
          color_response(RESPONSE_NEUTRAL)
          ink=15; cue=512
        end
        -- Make the chrome tile once per palette, in the sheet's top left.
        k=ink; j=-7
        while j<=7 do
          h=7-j*j/9
          k=k-1+2/k
          a=7-h
          while a<=7+h do
            sset(a,7+j,k)
            a=a+1
          end
          j=j+1
        end
        sset(4,3,ink); sset(5,3,ink); sset(6,3,ink)
        sset(6,12,7); sset(7,12,7)
        layer(OBJECTS)
      else end

      r=0.74+0.62*sin(t*0.77)
      s=sin(r); c=cos(r)
      r=0.82+0.56*sin(t*0.58)
      u=sin(r); w=cos(r)
      p=128+i32(sin(t*0.67)*58.0)
      q=120+i32(cos(t*1.29)*35.0)

      -- Two positive angles keep the far corners first.
      i=0
      while i<64 do
        x=fix(i-i/4*4)-1.5
        y=1.5-fix(i/4-i/16*4)
        z=1.5-fix(i/16)
        r=x*c+z*s; z=z*c-x*s
        x=20.0-1.6*(y*u+z*w)
        spr(0,p+i32(r*x)-7,q+i32((y*w-z*u)*x)-7,2,2)
        i=i+1
      end
    else
      cls(0)
      k=2; s=t; u=0.1+0.16*cos(t*0.75)
      r=268.0-t*26.0; w=0.94
      if row<512 then
        layer(PIXEL); w=1.3
        x=t*1.35; y=x-fix(i32(x))
        r=9.0+2.7*y
        s=t*0.65+u*y
        p=128+i32(sin(t)*32.0)
        q=128+i32(cos(x)*24.0)
        if row>=416 then
          layer(PLANAR)
          print("O R B Y S  /  POD  *  MIGA-80  *  LUA + PAULA",
                2336-row*5,q+92,15)
        else end
      else
        print("O R B Y S",110,124,9)
      end

      -- Each ring shares a single sine and cosine.
      while k<15 do
        a=i32(r*sin(s)); b=i32(r*cos(s))
        j=0
        while j<4 do
          if row>=416 then
            line(p+a,q+b,p-b,q+a,k)
          else
            tri(p+a,q+b,p+a-b,q+b+a,p-b,q+a,k)
          end
          h=a; a=0-b; b=h
          j=j+1
        end
        s=s+u
        r=r*w
        k=k+1
      end
    end
    flip()
    t=time()
  end
  music_stop()
end
