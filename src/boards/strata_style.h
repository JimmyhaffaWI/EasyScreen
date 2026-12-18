#pragma once
// Strata-only visual geometry. Included inside namespace strata after MAKE_COUNT.
// Maximum badge boxes in brand order. Board adapters preserve the image ratio.
// The compass column leaves room below the tape for one aligned model line.
struct BadgeSize { unsigned char w,h,compassW,compassH; };
static constexpr BadgeSize badges[]={
  {192,96,150,62}, // None
  {138,104,88,66}, // Acura
  {216,84,150,56}, // Audi
  {104,104,66,66}, // BMW
  {126,104,82,66}, // Buick
  {178,90,124,62}, // Cadillac
  {220,78,154,54}, // Chevrolet
  {240,60,184,42}, // Chrysler
  {248,40,198,32}, // Dodge
  {96,114,58,68}, // Ferrari
  {196,86,132,58}, // Ford
  {126,102,82,66}, // Honda
  {172,94,116,62}, // Hyundai
  {154,104,96,66}, // Infiniti
  {204,86,144,60}, // Jaguar
  {190,82,134,58}, // Jeep
  {212,60,152,44}, // Kia
  {110,110,68,68}, // Lamborghini
  {168,92,114,62}, // Land Rover
  {146,104,92,66}, // Lexus
  {64,124,36,68}, // Lincoln
  {134,104,84,66}, // Mazda
  {110,106,68,66}, // Mercedes-Benz
  {126,108,78,66}, // Mitsubishi
  {128,104,82,66}, // Nissan
  {94,112,56,68}, // Porsche
  {110,108,68,68}, // Ram
  {172,94,114,62}, // Subaru
  {116,108,72,66}, // Tesla
  {154,100,100,66}, // Toyota
  {106,106,66,66}, // Volkswagen
  {112,106,70,66}  // Volvo
};
static_assert(sizeof badges/sizeof badges[0]==MAKE_COUNT,"Update Strata badge sizes");
