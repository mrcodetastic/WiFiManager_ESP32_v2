CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I.. -Imocks

.PHONY: test clean

test: test_storage
	./test_storage

test_storage: test_storage.cpp mock_nvs.cpp ../WiFiManagerStorage.cpp ../WiFiManagerStorage.h
	$(CXX) $(CXXFLAGS) test_storage.cpp mock_nvs.cpp ../WiFiManagerStorage.cpp -o test_storage

clean:
	rm -f test_storage
