#pragma once
// Map design-grid edges to physical pixels, and invert the mapping for touch.
namespace crowstrata {
constexpr int W=480,H=320;
constexpr int x(int v){return v*W/320;}
constexpr int y(int v){return v*H/240;}
constexpr int logicalX(int p){return ((p+1)*320-1)/W;}
constexpr int logicalY(int p){return ((p+1)*240-1)/H;}
}
