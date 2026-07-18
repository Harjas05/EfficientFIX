all:
	c++ -std=c++17 -O2 -Wall -Wextra -pedantic -o fix_parser main.cpp

run: all
	./fix_parser

clean:
	rm -f fix_parser
