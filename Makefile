CXXFLAGS=-std=c++17 -O2 -Wall $(shell pkg-config --cflags gtk+-3.0)
all: mediamerge_v2 mediamerge-gui_v2
mediamerge_v2: cli_v2.cpp core_v2.cpp core_v2.hpp
	$(CXX) $(CXXFLAGS) cli_v2.cpp core_v2.cpp -o $@ $(shell pkg-config --libs glib-2.0)
mediamerge-gui_v2: gui_v2.cpp core_v2.cpp core_v2.hpp
	$(CXX) $(CXXFLAGS) gui_v2.cpp core_v2.cpp -o $@ $(shell pkg-config --libs gtk+-3.0) -pthread
