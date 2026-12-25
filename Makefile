CXXFLAGS=-std=c++17 -O2 -Wall $(shell pkg-config --cflags gtk+-3.0)
all: mediamerge_v1 mediamerge-gui_v1
mediamerge_v1: cli_v1.cpp core_v1.cpp core_v1.hpp
	$(CXX) $(CXXFLAGS) cli_v1.cpp core_v1.cpp -o $@ $(shell pkg-config --libs glib-2.0)
mediamerge-gui_v1: gui_v1.cpp core_v1.cpp core_v1.hpp
	$(CXX) $(CXXFLAGS) gui_v1.cpp core_v1.cpp -o $@ $(shell pkg-config --libs gtk+-3.0) -pthread
