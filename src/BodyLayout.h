#pragma once
// Selection metadata only. Read vertex, index and skin data from the live model.
// Each run is relative to its group's first triangle. Validate the original index
// stream (FNV-1a) before using any run. Both views start with this same mesh.
namespace BodyView {
struct Group {unsigned id,batch,start,count,vertices,stride,visibility,hash;};
struct Run {unsigned group,first,count;};
inline constexpr Group groupsCoat[]={
    {1,0,5784,2625,4302,52,2,0x8ae3a7eau},
    {2,0,13659,163,4302,52,2,0xcaa9d289u},
    {4,1,17373,335,557,52,2,0xa7fc4471u},
    {5,1,18378,164,557,52,2,0xeceacec9u},
    {6,2,18870,348,544,52,2,0x28d3e916u},
    {7,2,19914,204,544,52,2,0x9967f9d0u},
    {8,3,20526,342,1317,52,2,0x55f829e6u},
    {9,3,21552,7,1317,52,2,0x32af695cu},
    {13,5,27090,2653,5077,48,2,0x10c764ddu},
    {17,5,36309,1054,5077,48,2,0x37190bd7u},
};
inline constexpr Run runsCoat[]={
    {1,0,2625},{2,0,163},{4,0,335},{5,0,164},
    {6,0,348},{7,0,204},{8,0,342},{9,0,7},
    {13,0,1471},{13,1485,12},{13,1558,80},{13,1652,228},
    {13,2117,455},{13,2634,19},{17,0,1054}
};
inline constexpr Group groupsShirt[]={
    {2,0,13854,3713,7121,52,2,0x8eb3404au},
    {5,1,35070,1881,9359,52,2,0x4631f2afu},
    {14,3,71895,2265,6784,48,2,0x4a5beb79u},
    {15,3,78690,3388,6784,48,2,0x4c389e3eu},
};
inline constexpr Run runsShirt[]={
    {2,0,3713},{5,0,1881},{14,0,2265},{15,0,3388}
};
// Pre-surgery 33105. Keep the coat, undershirt, legs and exposed neck.
// Group 11 also contains two third-person hands. Omit both islands and
// leave the original first-person hands in 14 to HandOnlyGeometry.
inline constexpr Group groupsHuman[]={
    {2,0,6456,1085,2321,52,2,0x4f22885au},
    {3,1,9711,1239,1201,52,2,0x608a7525u},
    {4,2,13428,1550,1436,52,2,0x8073a62bu},
    {5,3,18078,42,47,52,2,0x6094a1ceu},
    {9,4,27804,2265,4344,48,2,0xe3052391u},
    {10,4,34599,760,4344,48,2,0xa2723fa1u},
    {11,5,36879,1756,1235,48,2,0x7f4bb849u},
};
inline constexpr Run runsHuman[]={
    {2,0,1085},{3,0,1239},{4,0,1550},{5,0,42},
    {9,0,2265},{10,0,760},{11,1021,8},{11,1471,4},{11,1486,270}
};
}
