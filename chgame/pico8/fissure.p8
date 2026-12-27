pico-8 cartridge // http://www.pico-8.com
version 42
__lua__
-- beyond the fissure
-- by tony mamacos

-- the whole game, on its own
-- bytecode: 320x200 polygons
-- drawn at 128x80. the data is
-- in the cartridges beside this

parts={{1,0,1},{3,4836,2},{7,9664,1},{7,14676,1},{7,14847,1},{7,15018,1},{7,15189,1},{7,15360,1}}

-- memory: three pages of the
-- game's at 0x8000, 0xa000 and
-- 0xc000. number: high byte
pages={[0]=0x80,0xa0,0xa0,0xc0,[255]=0xa0}
size=5120 -- of a page

-->8
-- loading: inflate, 8k window

function bases(first,extra)
	local r,b={},first
	for i=1,#extra do
		r[i-1]={b,extra[i]}
		b+=1<<extra[i]
	end
	return r
end
lens=bases(3,split"0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0")
lens[28]={258,0}
dists=bases(1,split"0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11")

-- a table for 9 bits, and one
-- for each length above that
function tree(sizes,from,n)
	local r,code={},0
	for l=9,15 do r[l]={} end
	for l=1,15 do
		for s=0,n-1 do
			if sizes[from+s]==l then
				local c,v=code,0
				for i=1,l do v=v<<1|c&1 c>>>=1 end
				v&=0xffff
				if l<=9 then
					for i=v,511,1<<l do r[9][i]=s<<4|l end
				else
					r[l][v]=s<<4|l
				end
				code+=1
			end
		end
		code<<=1
	end
	return r
end

function fill() -- more of the stream
	local left=0x2010+got-ip
	memcpy(0x2010-left,ip,left)
	ip=0x2010-left
	if half==0 then
		reload(0x2010,0,0x2100,"fissure"..cart..".p8")
	else
		reload(0x2010,0x2100,0x1000,"fissure"..cart..".p8")
		reload(0x3010,0x3200,0x1100,"fissure"..cart..".p8")
		cart+=1
	end
	half^^=1
	got=0x2100
	limit=0x2010+got-8
end

function bits(n)
	if(ip>=limit) fill()
	local v=(($ip>>>ik)<<16)&((1<<n)-1)
	ik+=n ip+=ik\8 ik&=7
	return v
end

function symbol(t)
	if(ip>=limit) fill()
	local v=($ip>>>ik)<<16
	local s=t[9][v&511]
	if not s then
		for l=10,15 do
			s=t[l][v&((1<<l)-1)]
			if(s) break
		end
	end
	ik+=s&15 ip+=ik\8 ik&=7
	return s>>>4
end

function inflate()
	local out,w,last={},0
	local function done()
		add(out,chr(peek(0,8192)))
		w=0
		bar(#out)
	end
	repeat
		last=bits(1)
		local kind=bits(2)
		local a,b
		if kind==2 then
			local nl,nd,nc=bits(5)+257,bits(5)+1,bits(4)+4
			local s={}
			for i=0,18 do s[i]=0 end
			local o=split"16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15"
			for i=1,nc do s[o[i]]=bits(3) end
			local t=tree(s,0,19)
			s={} local i=0
			while i<nl+nd do
				local c=symbol(t)\1
				if c<16 then s[i]=c i+=1
				else
					local v,n=0
					if c==16 then v=s[i-1] n=3+bits(2)
					elseif c==17 then n=3+bits(3)
					else n=11+bits(7) end
					for j=1,n do s[i]=v i+=1 end
				end
			end
			a,b=tree(s,0,nl),tree(s,nl,nd)
		else
			assert(kind==1)
			local s={}
			for i=0,287 do s[i]=i<144 and 8 or i<256 and 9 or i<280 and 7 or 8 end
			for i=288,319 do s[i]=5 end
			a,b=tree(s,0,288),tree(s,288,30)
		end
		while true do
			local c=symbol(a)\1
			if c<256 then
				poke(w,c) w+=1
				if(w==8192) done()
			elseif c==256 then break
			else
				local l=lens[c-257]
				local n=l[1]
				if(l[2]>0) n+=bits(l[2])
				l=dists[symbol(b)\1]
				local d=l[1]
				if(l[2]>0) d+=bits(l[2])
				local from=(w-d)&8191
				if d>=n and w+n<8192 and from+n<=8192 then
					memcpy(w,from,n) w+=n
				else
					for i=1,n do
						poke(w,@from) w+=1 from=(from+1)&8191
						if(w==8192) done()
					end
				end
			end
		end
	until last==1
	if(w>0) done()
	return out
end

function bar(n) -- how far it is
	poke(0x5f55,0x60)
	rectfill(57,121,70,122,shade)
	rectfill(57,121,57+n,122,light)
	flip()
	poke(0x5f54,0)
end

function load_part(n)
	quiet()
	code,blocks,shapes,polygons=nil
	poke(0x5f54,0) -- the low memory itself
	local p=parts[n==16009 and 8 or n-16000]
	cart=p[1] half=p[2]\0x2100
	got=0 ip=0x2010 ik=0 limit=0
	fill() ip+=p[2]%0x2100
	local b=inflate()
	local head=b[1]
	palettes=sub(head,1,512)
	poke(0x3200,ord(head,513,4352))
	-- in two strings, as one holds
	-- no more than 32767: the
	-- second is for pc below 0
	code,code2="",""
	for i=1,p[3] do
		if i<=4 then code..=b[1+i]
		else code2..=b[1+i] end
	end
	blocks={}
	for i=2,#b do blocks[i-2]=b[i] end
	forget()
	poke(0x5f54,0x80) -- page 0 is what sspr copies from
	poke(0x5f55,target)
	part=n
	v[0xe4]=20
	for i=0,63 do
		task[i]=nil task_next[i]=nil
		off[i]=0 off_next[i]=0
	end
	task[0]=1
	due=t()
end

function forget()
	shapes={} polygons={}
end

-->8
-- drawing

function get_shape(n)
	if(stat(0)>1700) forget()
	local b=(n>>>11)\1
	local s,o,r=blocks[b],(n&2047)*4+1,{}
	for i=1,(ord(s,o)<<8|ord(s,o+1))*4,4 do
		local h,l,c,xh,xl,yh,yl=ord(s,o+2,7)
		o+=7
		-- block, and place in it
		local a=c\32*8+h\32+(((h&31)<<8|l)>>>13)
		if(a==0) a=b+((o+1)>>>13) -- right here
		local p=polygons[a]
		if not p then
			local s,o=blocks[a\1],((a&0x.ffff)<<13)+1
			p={ord(s,o,3+3*ord(s,o+2))}
			polygons[a]=p
		end
		if(h|l|c\32==0) o+=#p
		r[i],r[i+1],r[i+2],r[i+3]=p,c&31,xh<<8|xl,yh<<8|yl
	end
	shapes[n]=r
	return r
end

function draw(n,x,y,z)
	local s=shapes[n] or get_shape(n)
	for i=1,#s,4 do
		local p,c,px,py=s[i],s[i+1],x+s[i+2],y+s[i+3]
		local w,h=p[1],p[2]
		if z then
			px=x+s[i+2]*z\1 py=y+s[i+3]*z\1
			w=w*z\1 h=h*z\1
		end
		px-=w\2 py-=h\2
		if px<320 and px+w>=0 and py<200 and py+h>=0 then
			if c<16 then polygon(p,c,z or 1,px,py)
			elseif c==16 then
				poke(0x5f5e,0xf8) -- only sets the bit that lightens
				polygon(p,8,z or 1,px,py)
				poke(0x5f5e,0xff)
			else polygon(p,c,z or 1,px,py,true) end
		end
	end
end

-- a pixel is ours if its middle is in the shape: at the right the last one is before
-- the edge, or shapes grow and close the gaps between them. a line keeps one pixel
function polygon(p,c,z,px,py,through)
	local y0,l0,r0=((py+p[4]*z)*.4+.5)\1,((px+p[5]*z)*.4+.5)\1,((px+p[6]*z)*.4-.1)\1
	local k=#p
	if ((py+p[k-2]*z)*.4+.5)\1==y0 then
		-- too low for a line of its own: give it one
		local lo,hi=p[5],p[5]
		for i=5,k,3 do
			lo=min(lo,min(p[i],p[i+1])) hi=max(hi,max(p[i],p[i+1]))
		end
		lo=((px+lo*z)*.4+.5)\1
		hi=max(lo,((px+hi*z)*.4-.1)\1)
		if through then sspr(lo,y0,hi-lo+1,1,lo,y0)
		else rectfill(lo,y0,hi,y0,c) end
		return
	end
	for i=7,k,3 do
		local y1,l1,r1=((py+p[i]*z)*.4+.5)\1,((px+p[i+1]*z)*.4+.5)\1,((px+p[i+2]*z)*.4-.1)\1
		local h=y1-y0
		if h>0 then
			if y1>0 then
				if through then
					local l,r,a,b=l0+.5,r0+.5,(l1-l0)/h,(r1-r0)/h
					for y=y0,min(y1,80)-1 do
						local n=r\1-l\1+1
						if(n>=0) n=max(n,1) sspr(l\1,y,n,1,l\1,y)
						l+=a r+=b
					end
				elseif l0==l1 and r0==r1 then
					if(l0<=r0+1) rectfill(l0,y0,max(l0,r0),y1-1,c)
				else
					local l,r,a,b=l0+.5,r0+.5,(l1-l0)/h,(r1-r0)/h
					if(y0<0) l-=a*y0 r-=b*y0 y0=0
					for y=y0,min(y1,80)-1 do
						if(l\1<=r\1+1) rectfill(l,y,max(l,r),y,c)
						l+=a r+=b
					end
				end
			end
			if(y1>=80) return
			y0=y1
		end
		l0=l1 r0=r1
	end
end

function page(n)
	return n==254 and front or pages[n]
end

function show(n)
	if n==255 then front=0xa0
	elseif n!=254 then front=pages[n&3] end
	v[0xf7]=0
	due+=v[255]/50
	local late=t()-due
	if(late>.1) due=t() -- do not try to catch up
	while t()<due do flip() end
	poke(0x5f55,0x60)
	if(next_pal) poke(0x5f10,ord(palettes,next_pal*16+1,16)) next_pal=nil
	memcpy(0x6600,front<<8,size)
	flip()
	poke(0x5f55,target)
end

-->8
-- the machine

function quiet()
	for i=0,3 do sfx(-1,i) end
end

-- an operation's bytes, itself too
lengths=split"3,3,4,3,1,1,3,4,4,6,2,4,2,3,3,2,1,0,3,4,4,3,3,3,3,0,6,6,9,6,6,6,6,6,6,6,6,6,6,6,6"
lengths[0]=4

op={
[0]=function(a,b,c) v[a]=b<<8|c end,
function(a,b) v[a]=v[b] end,
function(a,b) v[a]+=v[b] end,
function(a,b,c) v[a]+=b<<8|c end,
function(a,b) add(calls,pc) pc=a<<8|b end,
function() pc=deli(calls) end,
function() resume=pc pc=nil end,
function(a,b) pc=a<<8|b end,
function(a,b,c) task_next[a&63]=b<<8|c end,
function(a,b,c)
	v[a]-=1
	if(v[a]!=0) pc=b<<8|c
end,
false,
function(a) next_pal=a!=255 and a&31 or nil end,
function(a,b,c)
	for i=a,b&63 do
		if c==2 then task_next[i]=0
		elseif c<2 then off_next[i]=c end
	end
end,
function(a) target=page(a) poke(0x5f55,target) end,
function(a,b) memset(page(a)<<8,b,size) end,
function(a,b)
	local to,y=page(b),0
	if a<254 then
		a&=0xbf
		if(a&0x80>0) a&=3 y=v[0xf9]
	end
	a=page(a)
	if(a==to or abs(y)>199) return
	y=sgn(y)*((abs(y)*.4+.5)\1)*64
	if y<0 then memcpy(to<<8,(a<<8)-y,size+y)
	else memcpy((to<<8)+y,a<<8,size-y) end
end,
function(a) show(a) end,
function() pc=nil end,
false,
function(a,b) v[a]-=v[b] end,
function(a,b,c) v[a]&=b<<8|c end,
function(a,b,c) v[a]|=b<<8|c end,
function(a,b) v[a]<<=b end,
function(a,b) v[a]=(v[a]>>>b)&0xffff end,
function(a,b) sfx(a==255 and -1 or a,b) end,
function(a,b)
	a=a<<8|b
	if a==0 then quiet()
	elseif a>=16000 then part_next=a end
end,
false,
function(a,b,c,d,e) draw(a<<8|b,c<<8|d,e) end,
function(a,b,c,d) draw(a<<8|b,v[c],v[d]) end,
function(a,b,c,d,e)
	local f,how,z=ord(text,(pc&0x7fff)-3,3)
	c=how&1>0 and v[d] or c<<8|d
	e=how&2>0 and v[f] or e<<8|f
	how\=4
	draw(a<<8|b,c,e,how==1 and v[z]/64 or how==2 and z/64)
end,
function(a,b,c,d,e) if(v[a]==b<<8|c) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]!=b<<8|c) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]>b<<8|c) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]>=b<<8|c) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]<b<<8|c) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]<=b<<8|c) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]==v[b]) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]!=v[b]) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]>v[b]) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]>=v[b]) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]<v[b]) pc=d<<8|e end,
function(a,b,c,d,e) if(v[a]<=v[b]) pc=d<<8|e end,
}

function keys() -- 1 right 2 left 4 down 8 up 16 action
	local b=btn()
	return (b&2>0 and 1 or b&1>0 and 2 or 0)|(b&8>0 and 4 or 0)|(b&20>0 and 8 or 0)|(b&32>0 and 16 or 0)
end


_set_fps(60)
cls() palt(0,false) clip(0,0,128,80)
for i=0x80,0xe0,0x20 do memset(i<<8,0,0x2000) end
shade,light=1,13
v={} for i=0,255 do v[i]=0 end
task,task_next,off,off_next,calls={},{},{},{},{}
v[0x54]=0x81 v[0xbc]=0x10 v[0xc6]=0x80 v[0xf2]=4000 v[0xdc]=33
target,front,due=0xa0,0xa0,0
part_next=16001

while true do
	if(part_next) load_part(part_next) part_next=nil
	for i=0,63 do
		off[i]=off_next[i]
		local n=task_next[i]
		if(n) task[i]=n!=0 and n or nil task_next[i]=nil
	end
	local k=keys()
	local ud=k&8>0 and -1 or k&4>0 and 1 or 0
	v[0xfb]=ud v[0xe5]=ud
	v[0xfc]=k&1>0 and 1 or k&2>0 and -1 or 0
	v[0xfd]=k&15
	v[0xfa]=k\16
	v[0xfe]=k&15|(k&16)*8
	for i=0,63 do
		pc=task[i]
		if pc and off[i]==0 then
			resume=nil
			calls={}
			while pc do
				text=pc>0 and code or code2
				local o,a,b,c,d,e=ord(text,pc&0x7fff,6)
				pc+=lengths[o]
				op[o](a,b,c,d,e)
			end
			task[i]=resume
		end
	end
end
__label__
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
gggggggggggggggghhhhhhh444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
gggggggggggggggghhhhhhh444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
gggggggggggggggghhhhhh4444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
ggggggggggggggghhhhhh44444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
ggggggggggggggghhhhhh44444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
ggggggggggggggghhhhh444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
ggggggggggggggghhhhh444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
ggggggggggggggghhhh4444444444444444444444444444444444444444444444444444444444444444vvv444444444444444444444444444444444444444444
gggggggggggggghhhh4444444444v44444444444444444444444444444444444444444444444444444vvvvvvvvv44444444444444444444vvvvvvvvvvvvvvvvv
gggggggggggggghhhhvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvv44444444vvvvvvvvvvvvvvvvvvvvvvvv
gggggggggggggghhhhhvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvnnnnnnnnnnnvvvvvvvvvvvvvv
gggggggggggggghhhhhvvvvvvvvvvvvvvvvvvvvvvvvvvvvgvvvgvvvvvvvvvgvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvnnnnnnnnnnnnnnnnnvvvvvvvvvvvv
gggggggggggggghhhhhvvvvvvvvvvvvvvgnnnnnvnnnnnngnnggnngnnnnnnnnggnnnnnnnvvvvvnnnnngnngvnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnvvvv
gggggggggggggghhhhhhvvvvvvvvvvvvvgnnnnngnnnnnnvnngnnggnnnnnnnnggnnnnnnngvvvvnnnnngnngvnnnnnnnngninnninnnnnnnnnnnnnnnnnnnnnnnnvvv
ggggggggggggghhhhhhhvvvvvvvvvvvvvgnngnngnngggvvgnnnnggnnggnnnnngnnnngggnvvvvvgnnvvnnggnnnngggnnnnninnnnnnnnnnnnnnnnnnnnnnnnnnnnv
ggggggggggggghhhhhhhvvvvvvvvvvvvvgnnnnngnnnnngvvgnngvgnnvgnnnnnnnnnngvgngvvvvgnnvvnnnnnnnnnnngvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvv
ggggggggggggghhhhhhhhvvvvvvvvvvvvgnngnnnnnggggvvgnngvgnnvgnnnnnnnnnngvgngvvvvgnnvvnnggnnnnggggvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvv
ggggggggggggghhhhhhhhvvvvvvvvvvvvgnnggnnnnggggvvgnngvgnnggnnnnvnnnnnggnngvnnngnniinngvnnnnggggvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvv
ggggggggggggghhhhhhhhnnnnnvvvvvvvgnnnnngnnnnnnvvgnngvgnnnnnnnnvgnnnnnnnggnnnngnnnnnngvnnnnnnnngvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvv
ggggggggggggghhhhhhhhhnnnnnnnnnnngnnnnngnnnnnnvvgnngvgnnnnnnnnvgnnnnnnggnnnnngnnnnnnginnnnnnnngvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvv
ggggggggggggghhhhhhhhhnnnnnnnnnnnnnnvvvvvvvvvvvvvvggvvvvvvvvvvvvvvvvvvvnnnnnnnnnnnniiiiivivvvivvvvvvvvvvvvvvvvv44vvvvvvvtttttttt
ggggggggggggghhhhhhhhvvvvvvvvvvvggggggggvvvgggvvgggggggvvvgggggggvvgggnnnnggngggggggggnggggggggvvvvvvvvvvv44444ttttttttttttttttt
ggggggggggggghhhhhhhvvvvvvvvvvvvnnnnnnnngvgnnnggnnnnnnngvgnnnnnnnggnnngnngnngnnnnnnnnngnnnnnnnngviivvvv44444444ttttttttttttttttt
ggggggggggggghhhhhhhvvvvvvvvvvvvnnnnnnnngvgnnnggnnnnnnngvgnnnnnnnggnnngnngnngnnnnnnnnngnnnnnnnngvvvviv4444444444tttttttttttttttt
gggggggggggggghhhhhvvvvvv4vvvvvvnnnggggggvgnnnggnnggggggvgnngggggggnnngnngnngnnnggggnngnnnggggggvvvv444444444444tttttttttttttttt
gggggggggggggghhhhtttt444444444vnnngvvvvvvgnnnggnngvvvvvvgnngvvvvvgnnngnngnngnnngnngnngnnngvvvvvvvvv444444444ttttttttttttttttttt
gggggggggggggghhhhtttt444444444vnnnnnnngvvgnnnggnnnnnnnnvgnnnnnnnngnnngnngnngnnnnnnnnngnnnnnnnvvvvvv444444444ttttttttttttttttttt
gggggggggggggghhhttttt4444444444nnnnnnngvvgnnnggnnnnnnnnggnnnnnnnngnnngnngnngnnnnnnnnngnnnnnnngvvvvv44444444tttttttttttttttttttt
gggggggggggggghhtttttt4444444444nnngggggvvgnnngvggggggnngvggggggnngnnngnngnngnnnnnnggggnnngggggvvvvv44444444ttt4tttttttttttttttt
gggggggggggggghhtttttt4444444444nnngvvvvvvgnnngvvvvvvgnngvvvvvvgnngnnngnngnngnnngnnnnngnnngvvvvvvvvv4444444ttt44tttttttttttttttt
gggggggggggggghttttttt4444t44444nnngvvvvvvgnnngvnnnnnnnngvnnnnnnnngnnnnnnnnngnnnggnnnngnnnnnnnngvvvv4444444ttt44tttttttttttttttt
gggggggggggggggttttttt4444t44t44nnngvvvvvvgnnngvnnnnnnnngvnnnnnnnngnnnnnnnnngnnngnnnnggnnnnnnnngvvvv444444tttt44tttttttttttttttt
gggggggggggggggttttttt444ttt4t44nnngvvvvvvgnnngvnnnnnnnngvnnnnnnnngnnnnnnnnngnnngngnnngnnnnnnnngvvvt444444ttt444tttttttttttttttt
ggggggggggggggggttttt4444ttt4tt4ggggvvvvvvvggggvgggggggggvgggggggggggggggggggggggnngngvgggggggggvvvt444444ttt444tttttttttttttttt
ggggggggggggggggttttt4444ttt4tt444444vvvvvvvvvvvvvv444444444444444vvvvvvvvvnnnnntttvvgvvvvvvvvvvvvv444444tttt444tttttttttttttttt
ggggggggggggggggttttt4444ttt4tt444444vvvvvvvvvvvvv4444444444444444vvvvvvvvvvvvnttvtvvvvvvvvvvvvvvvv444444tttt444tttttttttttttttt
ggggggggggggggggttttt444tttt4tt444444vvvvvvvvvvv44444444444t444444vvvvvvvvvvvvvttvvvvvvvvvvvvvvvvvv444444tttt444tttttttttttttttt
gggggggggggggggggtttt4444tt4ttt4444444vvvvvvvvvv44444444444t444444vvvvvvvvvvvvttvvvvvvvvvvvvvvvvvvv44444tttt4444tttttttttttttttt
gggggggggggggggggtttt444t4t44tt4444444vvvvvvvvvv4444444444ttt4444vvvvvvvvvvvvvttvvvvvvvvvvvvvvvvvvv44444tttt4444tttttttttttttttt
gggggggggggggggggtttt444ttt44tt4444444vvvvvvvvvv4444444444ttt4444uvvvvvvvvvvvtttvvvvvvvvvvvvvvvvv444444ttttt4444tttttttttttttttt
gggggggggggggggggtttt444ttt444t4444444vvvvvvvvvv4444444444ttt444vuvvvvvvvvvvvttvvvvvvvvvvvvvvvvvv444444tttt44444tttttttttttttttt
gggggggggggggggggtttt444ttt444t4444444vvvvvvvvvv44t4444444ttt44vvuvvvvvvvvvvvttvvvvvvvvvvvvvvvvvvv4444ttttt44444tttttttttttttttt
ggggggggggggggggttttt44tttt44444444444vvvvvvvvvvt4tt444444tt44vvuuvvvvvvvvvvtttvvvvvvvvvvvvvvvvvvvv44tttttt44444tttttttttttttttt
ggggggggggggggggttttt44ttt444444444444vvviivvv4tt4t4444444tt4vvvvuvvvv4vvvvtttvvvvvvvvvvvvvvvvvvvvvvtttttt444444tttttttttttttttt
gggggggggggggggttttt444ttt4444444444444vviuvvtttt4t44444444t4vvvvt44444444ttttvvvvvvvvvv44444vvvvvvttttttt444444ttttttttttttthhh
gggggggggggggggttttt4444tt4444444444444vviuvvtttt4t444444444vvvttttttttttttttvvvvvvv4444444444444vtttttttt444444ttttttttthhhhhhh
gggggggggggggg444444444444444444444444444ko4t44444444444444vvtttttttttttttttvvvvvt4444444444444444444tttt444444tttttttthhhhhhhhh
gggggggggggggg44444444444444444444444444okolllll4444444444vtttttttttttttttttvvtttv44tttttttt44444ttttttt4444444llllllhhhhhhhhhhh
ggggggggggggg444444444444444444444444444kkolllllll4444444vtttvnnnttttttttttttttttttttttttttttttttttttttvvv4444llllllhhhhhhhhhhhh
ggggggggggggg44444444444444444444444444lkoollllllll44444tttvvvvvvttttttttttttttttttttttttttttttttttttttvvvv44llllllhhhhhhhhhhhhh
ggggggggggggg444444444444444444444444444kkuuiii4444444ttvvvvvvvvvttttvvtttttttttttttttttttttttttttttttvvvvvv44444hhhhhhhhhhhhhhh
ggggggggggggg4444444444444444444444444444kku4i444444444vvvvvvvvvvttttvttttttttttttttttttttttttttttttttvvvvvvv444hhhhhhhhhhhhhhhh
ggggggggggggg4444444444444444444444444444kko4i44444444vvvvvvvvvvvttttttttttttttttttttttttttttttttttttvvvvvvvvv444hhhhhhhhhhhhhhh
ggggggggggggg4444444444444444444444444444kkoi44444444vvvvvvvvvvvvtttttttttttvvvvvtttttttttttttttttttuuuuuuuuuuutthhhhhhhhhhhhhhh
ggggggggggggggtttttttttttttttttttttttttttkkoittttttttuuuuuuuuuuuuuttttttttttuuuuutttttttttttttttttttuuuuuuuuuhhhtthhhhhhhhhhhhhh
ggggggggggggggttttttttttttttttttttttttttkkktiittttttuuuuuuuuunnnntttttttttttuuuuttttttttttttttttttttuuuuhhhhhhhhhhhhhhhhhhhhhhhh
gggggggggggggiiiuuuuuuuuuuuuuuuuuuuuuuuuggiiuuuuttiuuuuuuuuunnntttttttttttttuuuuttttttttttttttttttttuuuhhhhhhhhhhhhhhhhhhhhhhhhh
gggggggggggggiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiilltiuuuuuuuuuutttvvvvvvvvttttuuuutttttttuuttttttttttttuhhhhhhhhhhhhhhhhhhhhhhhhhh
ggggggggggggiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiilllliiihuuuuuttuutttvvvvvvvvvvuuuutttttttuuuttttttttttthhhhhhhhhhhhhhhhhhhhggttiii
ggggggggggggiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiigglltighuuuutuuuuuttttttvvvvvvvnnnutttttttuuutttttttttthhhhhhhhhhhhhhhhhhgggggggggi
gggggggggggggggggggggggggggggggggggggggggggggggggtihuuuuuuuuuuttttttttttvvvvnnnntttttttuuuttttthtttthhhhhhhhhhhhhhhggggggggggggg
gggggggggggggggggggggggggggggggggggggggggggggggggtiuuuuuuuuuuutttttttttttttvnnuutttttttuuutthhhhhhhhhhhhhhhhhhhhgggggggggggggggg
gggggggggggggggggggggggggggggggggggggggggggggggghttuuuuuuuuuutttttttttttttttnuuutttttttuuhhhhhhhhhhhhhhhhhhhhggggggggggggggggggg
ggggggggggggggggggggggggggggggggggggggggggggggghhituuuuuuuuutttttttttttttttvuuuuttttuthhhhhhhhhhhhhhhhhhhhhhhggggggggggggggggggg
ggggggggggggggggggggggggggggggggggggggggggggghhhhutuuuuuuuuuttttttttttttttvtuuuuttttuthhhhhhhhhhhhhhhhhhhghhhggggggggggggggggggg
gggggggggggggggggggggggggggggggggggggggggggghhhhhututuuuuuutttttttttttttvtttuuuuttttuthhhhhhhhhhhhhhhgggggghgggggggggggggggggggg
ggggggggggggggggggggggggggggggggggggggggggghhhhhhtttttuuuuuttttttttttttvtttthhhhhuuuuuuhhhhhhhhhhhgggggggggggggggggggggggggggggg
gggggggggggggggggggggggggggggggggggggggggghhhhhhhtttttuuuutttttttttttvvttthhhhhhhhhhhuuhhhhhhhhhhggggggggggggggggggggggggggggggg
ggggggggggggggggggggggggggggggggggggggggghhhhhhhhtiuuuuuuuttttttttttvvvvhhhhhhhhhhhhhhuuhhhhhhhggggggggggggggggggggggggggggggggg
ggggggggggggggggggggggggggggggggggggggggghhhhhhhhtiuuuuuuttttttttttvvvvvhhhhhhhhhhhhhhhhhhhhhhhggggggggggggggggggggggggggggggggg
gggggggggggggggggggggggggggggggggggggggghhhhhhhhhtiuuuuuttttttttthhvvvvvhhhhhhhhhhhhhhhhhghhhhgggggggggggggggggggggggggggggggggg
gggggggggggggggggggggggggggggggggggggggghhhhhhhhhtitttttttttttthhhhhhhtthhhhhhhhhhhggggggggggggggggggggggggggggggggggggggggggggg
gggggggggggggggggggggggggggggggggggggggghhhhhhhhhttttttttttthhhhhhhhhhhhhhhhhhhhhhggggggggggggggggggggggggggggggggggttggggggggii
ggggggggggggggggggggggggggggggggggggggghhhhhhhhhhtttttttthhhhhhhhhhhhhhhhhhhhhhhhggggggggggggggggggggggggggggggggggtttttiggitiii
ggggggggggggggggggggggggggggggggggggggghhhhhhhhtttttttttthhhhhhhhhhhhhhhhhhhhhhhgggggggggggggggggggggggggggggggggggtttttiiiitiii
ggggggggggggggggggggggggggggggggggggggghhhhhhhtttttttttttthhhhhhhhhhhhhhhhhhhgggggggggggggggggggggggggggggggggggggttttttiiiitiii
gggggggggggggggggggggggggggggggggggggghhhhhhhhhttttttttttthhhhhhhhhhgggggggggggggggggggggggggggggggggggggggggggggtttttttiiiiiiii
gggggggggggggggggggggggggggggggggggggghhhhhhhhtttttttttttthhhhhhhggggggggggggggggggggggggggggggggggggggggggggggggtttttttiiiiiiii
ggggggggggggggggggggggggggggggggggggghhhhhhhhttttttttttttthhhhhhhgggggggggggggggggggggggggggggggggttggggggggggggttttttttiiiiiiii
ggggggggggggggggggggggggggggggggggggghhhhhhhtttttttttttttttthhhhhgggggggggggggggggggggggggggggggggtttttiigittiiittttttttiiiiiiii
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
