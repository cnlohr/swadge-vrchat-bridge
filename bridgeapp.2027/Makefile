all : bridgeapp

CFLAGS:=-g -O2 -DLINUX -lX11 -ludev -lGL -lm

CFLAGS+=-I../ch32fun/minichlink

LDFLAGS:=../ch32fun/minichlink/minichlink.so

bridgeapp : bridgeapp.c
	gcc -o $@ $^ $(CFLAGS) $(LDFLAGS)

clean :
	rm -rf bridgeapp

#tcc bridgeapp.c C:\windows\system32\user32.dll -lgdi32 -lkernel32 -lpsapi -o bridgeapp.exe -lopengl32 -lws2_32 -lsetupapi -run
