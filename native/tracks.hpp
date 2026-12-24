#pragma once
// Layout/name catalog from blender-swe1r; see THIRD_PARTY.md.
struct TrackEntry {
    unsigned model, spline;
    const char *name;
};
inline constexpr TrackEntry trackCatalog[] = {
    {115, 74, "The Boonta Training Course"},
    {1, 10, "The Boonta Classic"},
    {128, 6, "Ando Prime Centrum"},
    {129, 50, "Inferno"},
    {130, 11, "Beedo's Wild Ride"},
    {131, 21, "Howler Gorge"},
    {132, 22, "Andobi Mountain Run"},
    {133, 24, "Aquilaris Classic"},
    {134, 26, "Sunken City"},
    {135, 28, "Bumpy's Breakers"},
    {136, 29, "Scrapper's Run"},
    {137, 32, "Dethro's Revenge"},
    {138, 33, "Abyss"},
    {139, 49, "Baroo Coast"},
    {140, 44, "Grabvine Gateway"},
    {141, 51, "Fire Mountain Rally"},
    {142, 52, "Mon Gazza Speedway"},
    {143, 53, "Spice Mine Run"},
    {144, 54, "Zugga Challenge"},
    {145, 65, "Vengeance"},
    {148, 66, "Executioner"},
    {231, 67, "The Gauntlet"},
    {232, 68, "Malastare 100"},
    {233, 58, "Dug Derby"},
    {315, 60, "Sebulba's Legacy"},
};
