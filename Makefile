CXX      ?= g++
CXXFLAGS ?= -O2 -Wall
LDFLAGS  ?= -lhidapi-hidraw
TARGET   = scrollknob_u2if

all: $(TARGET)

$(TARGET): scrollknob_u2if.cpp
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDFLAGS)

install: $(TARGET)
	install -m 755 $(TARGET) /usr/local/bin/$(TARGET)

clean:
	rm -f $(TARGET) *.o
