CC = g++

CFLAGS = -O2 -Wall -std=c++17 -DGL_SILENCE_DEPRECATION
INCLUDES = -Iinclude -I/opt/homebrew/include -Iimgui
LIBDIRS = -L/opt/homebrew/lib

LIBS = -lglfw -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo

SRCS = main.cpp glad.c imgui/imgui.cpp imgui/imgui_draw.cpp imgui/imgui_tables.cpp imgui/imgui_widgets.cpp imgui/imgui_impl_glfw.cpp imgui/imgui_impl_opengl3.cpp

OBJS = main.o glad.o imgui.o imgui_draw.o imgui_tables.o imgui_widgets.o imgui_impl_glfw.o imgui_impl_opengl3.o

BIN = app

$(BIN): $(OBJS)
	$(CC) $(OBJS) $(LIBDIRS) $(LIBS) -o $(BIN)

main.o: main.cpp
	$(CC) $(CFLAGS) $(INCLUDES) -c main.cpp

glad.o: glad.c
	$(CC) $(CFLAGS) $(INCLUDES) -c glad.c

imgui.o: imgui/imgui.cpp
	$(CC) $(CFLAGS) $(INCLUDES) -c imgui/imgui.cpp -o imgui.o

imgui_draw.o: imgui/imgui_draw.cpp
	$(CC) $(CFLAGS) $(INCLUDES) -c imgui/imgui_draw.cpp -o imgui_draw.o

imgui_tables.o: imgui/imgui_tables.cpp
	$(CC) $(CFLAGS) $(INCLUDES) -c imgui/imgui_tables.cpp -o imgui_tables.o

imgui_widgets.o: imgui/imgui_widgets.cpp
	$(CC) $(CFLAGS) $(INCLUDES) -c imgui/imgui_widgets.cpp -o imgui_widgets.o

imgui_impl_glfw.o: imgui/imgui_impl_glfw.cpp
	$(CC) $(CFLAGS) $(INCLUDES) -c imgui/imgui_impl_glfw.cpp -o imgui_impl_glfw.o

imgui_impl_opengl3.o: imgui/imgui_impl_opengl3.cpp
	$(CC) $(CFLAGS) $(INCLUDES) -c imgui/imgui_impl_opengl3.cpp -o imgui_impl_opengl3.o

clean:
	rm -f $(OBJS) $(BIN)