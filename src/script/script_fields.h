#pragma once
#include <cstddef>
#include <cstdint>
struct lua_State;
void strict_keys(lua_State*,int,const char* const*,const char*);
std::size_t array_length(lua_State*,int,std::size_t,const char*);
std::uint32_t color_at(lua_State*,int);
void float_field(lua_State*,int,const char*,float*,double,double);
void int_field(lua_State*,int,const char*,int*,int,int);
void color_field(lua_State*,int,const char*,std::uint32_t*);
