# Efficient FIX Message Parsing in C++

This project parses FIX protocol messages efficiently by scanning the input once and keeping field values as lightweight string views.

## Build

```bash
c++ -std=c++17 -O2 -Wall -Wextra -pedantic -o fix_parser main.cpp
```

## Run

```bash
./fix_parser
```

To parse a real FIX log file:

```bash
./fix_parser sample_fix.log
```
