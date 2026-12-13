#version 460 core
                                                                                         
                                                                                                
                                                                                              
                                                                                  
                                                                                 
// Alpha fragments must be rejected before depth writes.
layout(early_fragment_tests) in;
#define EARLY_DEPTH
#include "pbr.frag"
