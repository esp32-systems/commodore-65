10 rem c65 demos : the menu (start). dload, not run "name" : in a program, the rom
15 rem gives ?break in run "name" (the 911210 rom's bug), and dload runs it.
20 print chr$(147);"c65 demos":print
30 for i=1 to 11:read n$,d$:print i;tab(5);n$;tab(16);d$:next
40 print:print "a number, then return (0 for basic)"
50 print "reset to leave a demo":print
60 input k:if k<1 or k>11 then end
70 on k goto 110,120,130,140,150,160,170,180,185,190,195
110 dload "keyboard"
120 dload "sound"
130 dload "joystick"
140 dload "mouse"
150 dload "modes"
160 dload "sprites"
170 dload "multiplex"
180 dload "music"
185 dload "blitter"
190 dload "hello"
195 dload "helloworld"
200 data keyboard,"the key matrix, live"
210 data sound,"the sid's voices and waveforms"
220 data joystick,"both joystick ports"
230 data mouse,"a 1351 mouse in port 1"
240 data modes,"the display modes"
250 data sprites,"sprites, priority, collisions"
260 data multiplex,"32 sprites, by raster"
270 data music,"both sids, all six voices"
275 data blitter,"the dma controller"
280 data hello,"a basic program"
290 data helloworld,"the kernal : a base"
