-- title:   arduino-tic80 demo
-- author:  arduino-tic80
-- desc:    bouncing box, moves with the gamepad/keyboard mapped in TIC80.cpp
-- script:  lua

x,y=112,64
dx,dy=1,1

function TIC()
	if btn(0) then y=y-2 end
	if btn(1) then y=y+2 end
	if btn(2) then x=x-2 end
	if btn(3) then x=x+2 end

	x=x+dx
	y=y+dy
	if x<0 or x>232 then dx=-dx end
	if y<0 or y>128 then dy=-dy end

	cls(0)
	rect(x,y,8,8,12)
	print("ARDUINO-TIC80",70,4,15)
	print("ARROWS/GAMEPAD TO MOVE",46,120,14)
end
