#pragma once
// Nexus visual geometry; included inside namespace nexus after Layout.
namespace style {
inline Layout referenceLayout(bool por){
  return por ? Layout{{35,10,250,240},{70,75,180,100},{70,175,180,35},
                        {16,260,288,50},{16,317,288,50},{10,378,148,36},{162,378,148,36},{12,427,296,43},{12,370,296,1}}
                : Layout{{10,6,224,224},{52,73,140,78},{66,151,112,28},
                        {246,26,222,84},{246,124,222,84},{8,235,232,32},{242,235,230,32},{12,272,456,40},{12,230,456,1}};
}
}
