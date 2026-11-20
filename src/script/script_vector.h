#pragma once
#include "shiny/state.h"
struct lua_State;
void sc_script_vector_register(lua_State*);
void sc_script_vector_describe();
ScValue sc_script_vector_contracts();
