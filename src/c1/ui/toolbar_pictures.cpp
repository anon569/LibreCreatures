#include "toolbar_pictures.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <string_view>

namespace creatures1::ui {
namespace {

// The bitmaps' own height; a button shows no more than the first 15 rows.
constexpr int kBitmapHeight = 16;

constexpr std::uint32_t kSilver = 0xc0c0c0;

// A colour and the letter that stands for it in a drawing.
struct Tone {
    char letter;
    std::uint32_t colour;
};

// The button's face and the colours of the bitmaps, for every drawing.
constexpr Tone kCommonTones[] = {
    {'.', kFacePixel}, {'#', 0x000000}, {'x', 0x808080}, {'s', kSilver},
    {'W', 0xffffff},   {'m', 0x800000}, {'R', 0xff0000}, {'o', 0x808000},
    {'Y', 0xffff00},   {'g', 0x008000}, {'G', 0x00ff00}, {'t', 0x008080},
    {'C', 0x00ffff},   {'n', 0x000080}, {'B', 0x0000ff}, {'p', 0x800080},
};

// Finer tones of some drawings, each hue from dark to light: the shade on
// white, the eggs, the pulse, the globe and the leaves.
constexpr Tone kWhiteTones[] = {{'a', 0xe0e0e0}};
constexpr Tone kHatcheryTones[] = {
    {'a', 0x780000}, {'b', 0x880000}, {'c', 0x980000}, {'d', 0xb00000},
    {'e', 0xc00000}, {'f', 0xd80000}, {'h', 0xe80800}, {'i', 0xf81000},
    {'j', 0xe05858}, {'k', 0xf05858}, {'l', 0xffb0a8}, {'q', 0x784800},
    {'r', 0x903000}, {'u', 0x905800}, {'v', 0xa86800}, {'w', 0xb84000},
    {'y', 0xc07800}, {'z', 0xd05000}, {'A', 0xe06000}, {'D', 0xf06800},
    {'E', 0x886800}, {'F', 0x908800}, {'H', 0xa09000}, {'I', 0xa8a000},
    {'J', 0xb8b000}, {'K', 0xc09800}, {'L', 0xc8b800}, {'N', 0xd0c800},
    {'O', 0xd8a000}, {'P', 0xe0d000}, {'Q', 0xf0c000}, {'S', 0xf0e808},
    {'T', 0xffe000}, {'U', 0xe8e028}, {'V', 0xf0e858}, {'X', 0xf0e880},
    {'Z', 0xf8f8d8}, {'!', 0x006898}, {'$', 0x0078a0}, {'%', 0x0890b0},
    {'&', 0x00b0c0}, {'*', 0x00c8d0}, {'+', 0x2098b8}, {'-', 0x08d8e0},
    {'/', 0x30b8c8}, {':', 0x30c8d8}, {';', 0x28d8e8}, {'<', 0x28e8f0},
    {'>', 0x48e8f0}, {'@', 0x50d8e8}, {'^', 0x58f0f8}, {'_', 0x68e8f0},
    {'|', 0x78f8f8}, {'~', 0x90f0f8}, {'(', 0xa8f8f8}, {')', 0xc8f8ff},
    {'[', 0xe0ffff},
};
constexpr Tone kHealthTones[] = {
    {'a', 0x00b800}, {'b', 0x00d800}, {'c', 0x28ffaa}, {'d', 0x48ff60},
};
constexpr Tone kWebTones[] = {
    {'a', 0x949000}, {'b', 0x009800}, {'c', 0x00b800}, {'d', 0x00d800},
    {'e', 0x00f800}, {'f', 0x50f850}, {'h', 0xa0ffa0}, {'i', 0x008888},
    {'j', 0x0000a0}, {'k', 0x0000b0},
};
constexpr Tone kEcologyTones[] = {
    {'a', 0x005800}, {'b', 0x007000}, {'c', 0x008800}, {'d', 0x00e000},
    {'e', 0x48e848}, {'f', 0x90ff90},
};

// One of the lists above, or none.
struct Tones {
    constexpr Tones() = default;
    template <std::size_t kCount>
    constexpr Tones(const Tone (&tones)[kCount])
        : first(tones), last(tones + kCount) {}

    const Tone* first = nullptr;
    const Tone* last = nullptr;
};

struct Drawing {
    // The 64-bit FNV-1a hash of the picture it is for.
    std::uint64_t picture;
    // What it has besides the common tones.
    Tones tones;
    // Its pixels from the top left, row by row, each a letter: that of a
    // tone, or '=' for the enlarged picture's pixel.  A number tells how many
    // pixels of the letter behind it follow.
    std::string_view pixels;
};

constexpr Drawing kDrawings[] = {
    {0x0af5f29dbd00c748, kWhiteTones,  // Speak
     "104=.s10=s.17=#2=a8Wa2=#13=.2=a14=a2=.9=#=a2W14=2Wa=#8=a22=a6=#aW22="
     "Wa#3=s28=s3=a26=a4=W26=a4=W26=a4=W26=s4=W26=s4=a26=s3=s26=s=s3=#aW"
     "22=Ws#6=a21=as8=#=a2W14=a2s=#9=.2=a11=a3s2=.12=.7=6s2=#15=3.4=s6=s."
     "18=.3=s27=.2=s=.26=.=s29=.2=.28=.31=.119="},
    {0xc048aaa44af291a7, {},  // Help
     "11=s8#s23=o6Yo21=#oY6W3Yo#18=o2W6=2W2Yo16=#oW3=4o3=WY2o#13=.2=W2=3o"
     "2=o2=W=2o=.13=oW3=2o=2.3=W=Y2o14=YW=Y2o6=YW=Y2o14=YW=Y2o6=YW=Y2o14=Y"
     "W=3o3=.=oW2=Y2o13=.=4o=.3=oW3=2o=.20=.=oW2=2Y2o#15=4.3=oW3=Y2o21=.=o"
     "W2=2Y2o#22=oW3=Y2o24=YW=2Y2o#24=YW=Y2o26=YW=2o=.25=YW=2o=.25=YW=2o=."
     "25=YW3o=.25=#3o32=.26=10.22=2.4#4.22=.4=o=3.23=Y2W2=o=2.22=#YW3Yo25="
     "#4Y2o26=#4o#27=4#46="},
    {0x6a17938516e90e42, {},  // Track Norn
     "42=4.4#2.22=2.=#2=Ws=x22=2.#Wx2Wxs23=.=W2x2W2xs#17=5.=3W2n3s=3.14=5."
     "=2Ws2n3s=3.12=4.4#s2x2s2xs4#=.10=2.=#2=Ws=sx2sxs#s3=s11=2.#Wx2Wxs=4C"
     "#s4W=s=.8=.=W2x2W2xs4#s5W2=s9=.=3W2n3s3#s3W=x4Ws=.6=.=2Ws2n3s2#s=2W="
     "2Wx4Ws8=#s2x2s2xs#s4WxWsx3W2sx#8=sx2sxs#s2W2G2W2x3W2s2x#7=x#4C#s2WGW"
     "Gg5W2s3x#9=2#2=s3W2G2g4W2s4x#5=7.=5W2g4W2s4x#6=7.=10W2s4x#5=4.6#9W2s"
     "4x#6=3.=2W2=t2=7W2s4x#5=2.Y2=.=2W2C=n=5W2s4x#6=.2=Y.=.=2W2Ctn=3W2s4x"
     "#10=.Y2=.=2W2Ct2#Wxs4x#9=Y.2=Y.=.=2W2C#2=5x#9=2.Y2=.Y2=.=2WC#2=#3x#"
     "10=.2=Y.2=Y.=.=2W#3=3#14=.Y2=.Y2=.#W#19=.2=Y.2=Y.2=#20=Y=Y=Y=Y=Y=Y"
     "22=Y=Y=Y=Y=Y52="},
    {0x951099e48a80b25e, {},  // Creature's view
     "69=#31=#2.29=#=.32=2.s#9=s11=#6=.=#tC4W2C2t=#10=#=.2=.=#t2C3W3C5t=#"
     "13=.=#2t5C9t#8=.5=4#8=#5t#7=2.4=4#8=4#3t#6=2.#x5s5n2=3n3=#=2t#5=.=x"
     "5W6n2=4ns=2#3t#5=#4W=n4B4#4Bns2=#2t6=#4W=n2B2W4#=3Bn2s=2#2t#4=s2W3=n"
     "B=2W4#2=2Bn=2s2=#t=.3=3W3=nB=Ws4#2=BCn=W2s=2#t4=5W=n2B2=4#2=BCn2=3s"
     "7=s4W=n2B2=4#2=2Cn3=4s4=.=5Wn3B=2#2=#3Cn4W3s=.2=.=5Wn4B2#2=4Cn4W2s2="
     ".3=#s5Wn6B4Cn4W3s8=5W2n4B4C2n3W3sx8=s5W2nB4C=2n3W4s#7=.=s6W6n3W5sx#"
     "10=x12W6sx#10=.2=s8W7sx#15=x12sx2#14=2.3=7sx22=s8=#s22=8.44="},
    {0xa7b0148ea1b913a1, {},  // Which is my Norn
     "69=s5#s24=2#o3=o2#22=#o=4W2=o#20=#oW=4YW2=o#2=9#7=#oW5=Y=W2=o#=#6=W#"
     "7=#=W=o=2#o=W3=#=#6=W=2x5=#2=2o#.=#=W3=#=#6=W=2x6=#o=#2.#oW2=o=#=#6="
     "W=2x7=2#2.#oW2=2o#.=#6=W=2x10=#oW2=o=#3=#6=W=2x9=#oW2=2o#.3=#6=W=2x"
     "9=#=W3=#5=#6=W=2x9=#=W=o#.5=#6=W=2x9=#=W=o#.5=#6=W=2x9=#=W2o#.5=#6=W"
     "=2x10=#o=#2.5=#6=W=2x11=2#3.5=#6=W=2x10=4.3=5#7=3#10=.3#3=#s13=s9=#"
     "2=o#.2=#s11=s=3x5=#=2W2=#2=.#s9=s#4x5=#YWY2=#4=#s7=s=4xs6=#o2=#.4=.#"
     "s5=s#4xs8=3#8=#s3=s=4xs20=.#s=s#4xs23=#2=4xs24=.#4xs25=2.3xs26=3.xs"
     "39="},
    {0x2731d6c49ef948e3, kHatcheryTones,  // Hatchery
     "70=s6#s23=2#h2i2ki=#.20=#fh2ik2lkih#19=#f2hTkl2Wlk2h=.s6#s8=#efhQDkl"
     "2Wlk2hf=#P3S2P2#8=eAQA2fj2lkh2f#2P2S3U2PL#5=#eOQA4f6#4PU3XUP2v#3=.#"
     "2Oz2ef2#3;3:2#PUVZWZVUyvu#2=s#O4e#@>2_~_3@&#UX3WXUPLJ#3=y2deO=@>_~)("
     "~_2@:&#VZWZVUPLJH#2=c2d2O=@>~[W[~2>@:&#U3XU2PLvu#2=cw2O=@2>~3W~><_:&"
     "%#3U3PLvu#s=3yz=_<>~3W~><_:&%#P2NOyKLvuF#=2ycd=_<>~[W[~2>_-&%#P2N2yv"
     "LJHF2=y2c=@_<>|()~_2>_-&%+#2NKvKLJHF2=2bc#@_2<^2|_><2_*&2+#N5LIHF2=a"
     "by#@_3<3><2_-*&/+#5LJI2q=m=uy#:2_5<3_-*&/+#4LvuI2q=m=ur#:2_4<3_-2*2/"
     "+#2v2JvuH2F2=#ra#:8_2-2*2/$#2v3JIH2F=2o=a#&7_2-2*:2/!#4JIH2F=m=p=a#&"
     "2;3_2;2-*2:%$!#J4IEqE#2o=o=a#&2-2;3-2*2:%$#J4IH3q#4=o2=2&4-2*2:2+$!#"
     "2I2uHFEq=4o2=p=3&4*2:2+2$!#2Huq4F=o2=pm=om#4&3:2+2$!#4H4F#=m=o=2m2o#"
     "2$5/+2$2!#7F2=o=pm=o=mpm=$4+3$2!=6F2#=2m3=mpo=mom2=!2$3!2#o5=#4=m3om"
     "2om2omom6#mom2om2omomomopo"},
    {0x77b9a8a1231ea7d5, kWhiteTones,  // L-plate, for a kit without a picture
     "99=19#13=#15Wa#s#11=.=15Wa=as#10=.=15Wa=Was#9=.6=6R4=a=2Was#8=.6=6R"
     "4=a=3Was#7=.5=W5=R4=a=W2=Was#6=.5=W5=R4=a2=2#2=3#5=.5=W5=R5=Wa6s#5=."
     "5=W5=R5=2W6a#5=.5=W5=R5=7Wa#5=.5=W5=R5=7Wa#5=.5=W5=R11=Wa#5=.5=W5=R"
     "11=Wa#5=.5=W5=R11=Wa#5=.5=W5=R11=Wa#5=.5=W5=9R3=Wa#5=.5=W5=9R3=Wa#5="
     ".5=W13=R3=Wa#5=.5=W13=R3=Wa#5=.5=W13=R3=Wa#5=.5=W13=R3=Wa#5=.5=14W4="
     "Wa#5=.5=14W4=Wa#5=.=24a#5=.=22#2=#5=26.6=26.36="},
    {0xe97302b104436d92, kHealthTones,  // Health Kit
     "162=#26=.3=#p#23=#p4=#g3=s#4=#s2=.s4=2#s=.=g#2.=#g3=#2G2c2G#2=.#2G2c"
     "2G#=.=g#3.=a#.=GdcC=cd3=#=dc2CcdG=.=a#2.=gCg=GdGb3gad2G=da3gbGdG=gC"
     "2=.=aCa=Gda=3#gGd=dGg3#gadG=a=a=.=GCG=Gda#3.2=G=G=#3.#adG=G=G=.=G=G="
     "Gda#3.2=#G#=4.#adG#GC3=2dc4da#3.2=#=#=4.#a4dc3d2=2G2=Ga=.4=#=#3=2.#a"
     "4=2G2=8#=.4=.#4=2.10#4Gc4G#11=#4Gc5G4dC4dG#9=#G4dC5d3#=CG2a2dG#7=#G"
     "2d2a=CG4#2.#=CG2#gGdG#5=#GdGg2#=CG#5.=aCa#.#gGdG#3=#Gd=g#.=aCa=5.=gC"
     "g#2.#gGdG#=#GdGg#2.=gCg=3.2=.2=#4.#gGdG=Gd=g#4.2=#2.4=.=a#5.#gGdcdGg"
     "#5.=a#2.4=.2=#6.#gGC=g#3.2=.2=#2.4=.2=#7.#gCg#4.2=.2=#2.4=.2=#2.2=4."
     "#g#3.4=.2=#2.4=2.#3.2=5.#4.4=2.#3.6=2.6=6.8=2.8=2.6=6.8=2.36="},
    {0x2360fd9c6eea5f61, {},  // Injector Kit
     "78=4#28=m2Rm2#23=#m6Rm#22=m2R2=4Rm#21=2R2Ws4Rm#18=.=m2=2Ws4=2m#17=."
     "4=2sR3=3m#17=.=2R4=2R=3m#17=.2=R4=2R4m#17=2.#=2R2=R=3m19=2.#m2=2m2="
     "3m21=.=s=4mxs#22=Ws=4msWx#14=.5=Wsx5=#sWx4=#8=#=g2Gg=#s=5.=#s2=n2Bn"
     "2#6=g2=4Gg=2.2=4.#n2B2=2Bn#3=#gG2=5Gg=.2=3.=n=2B2=3Bn#=.=2G2Ws=2G=g="
     "6.#2B2WsB2=Bn#2=g2G2Ws=2G=2g5=#=2B2WsB2=B2n#=G2=2s2G4=g=4Wx=2B2s2B2="
     "3n#=G2=4G4=g=4sx=6B2=3n#=g2G2=2G=g2=g5=#3=2B2=B=3n#.=2G2=2G2g3=6.#2="
     "2B4=2n#2=#gG2=2g2=2g#5=.=n=2B6n#4=5g2=g7=2.#8n#5=#=4g=#9=.2=4n2#7=."
     "4=.10=3.3=#101="},
    {0x5e4e8a6353ea9776, kWebTones,  // Web
     "40=2.s9=#s18=.#=9ed2#15=.2=4e2f3h2fe2d=#14=2k2e2fh4W2hf4d#10=.=3k2ef"
     "h5Wh2f2i2dc#10=5kef2h2W2h2fe3id2c#4=3.=j5k2e6f3e3id3c#.2=3.=j6k9e4id"
     "3c#.2=2.2#2=2#2=2#2=6#2=6#2=3.=2W=n2s=n2W=8W=8W#2.=2W=n2W=n2W=8W=9W="
     ".=2W=n2W=n2W=2W3#4=2W4=#2W=.=2W=n2W=n2W=2W#5n=2W#4n2W#.=2W=n2W=n2W="
     "2W#5n=2W#3n3W#.=2W=n2W=n2W=8W=7W#2=.=2W=n2W=n2W=8W=8W2=.=2W#n2W#n2W="
     "2W#6=2W2=2#3W=.=2Ws#2W#s2W=2W#5n=2W=n2=#2W=.=s2Ws2Ws2Ws=2W#5n=2W#4n"
     "2W#.=#8W#=8W=9W#2.=s2W2s2Ws=#8W#8W#=2.10=2#6=2#6=2#4=.3=2b3a3b4=n5="
     "3gn#5=.3=nb3a2b11=2g2n#8=n2=b2a2b3=2n2g2o3g2n#8=.3=n3b4=n=g=2o3gn#"
     "12=3n2b2=2n2g2=2o3g#12=.2=n4=2ng3=o2g=#15=.#=3n2g4og2#17=2.s9=#s42="},
    {0x6cb8c2c63d2f2afb, {},  // Play
     "166=s3.27=x2=s.27=Wsx2#s3.23=W2=sx2=s.23=W4=sx2#s3.19=W=C4=sx2=s.19="
     "W=.2C2W2=sx2#s3.15=W=.8=sx2=s.15=W=.4=2C2W2=sx2#s3.11=W=.12=sx2=s."
     "11=W=.8=2C2W2=sx2#s.9=W=.16=sx2#9=W=.17=n2#9=W=.12=2Gtn2#s.9=W=.13=n"
     "2=s.11=W=.8=2Gtn2#s3.11=W=.9=n2=s.15=W=.4=2Gtn2#s3.15=W=.5=n2=s.19=W"
     "=.2Gtn2#s3.19=W3=n2=s.23=Gtn2#s3.23=n2=s.28=s3.118="},
    {0xcb010cee9917d5ed, {},  // Pause
     "164=8#6=8#10=#7WC5=#7WC9=#7WC5=#7WC9=#2W3=2.C5=#2W3=2.C9=#2W5=C5=#2W"
     "5=C9=#2W5=C5=#2W5=C9=#2W5=C5=#2W5=C9=#2W5=C5=#2W5=C9=#2W5=C5=#2W5=C"
     "9=#2W5=C5=#2W5=C9=#2W5=C5=#2W5=C9=#2W5=C5=#2W5=C9=#2W5=C5=#2W5=C9=#"
     "2W5=C5=#2W5=C9=#2W5=C5=#2W5=C9=#2W5=C5=#2W5=C9=#2W5=C5=#2W5=C9=#2W5="
     "C5=#2W5=C9=#2W5=C5=#2W5=C9=#2W5=C5=#2W5=C9=#2W5.C5=#2W5.C9=#2WG4=G5="
     "#2WG4=G10=W7G6=W7G133="},
    {0xcc3c957ebdb3e181, {},  // Biochemistry Kit
     "15=x30=.#30=.#28=3.=2.26=3.=2.26=2.2=#.26=.#Ws=#24=3.=Wsx=2.22=2.7=."
     "22=.=g5=g23=.2=W4=g23=.2=WG=3g23=.2=W2G2=g23=.2=W=4g23=.2=W4=g23=.3="
     "G=3g23=.3=2G2=g23=.=7x23=.5=2sx23=.5=2sx23=.5=2sx23=.5=2sx23=.5=2sx"
     "21=2.11=.18=.=s5W3s2x21=2#2=2#2=3#23=.=s2x25=3.=Wsx=2.22=2.7=.23=#s"
     "3W2sx#24=7#45="},
    {0x54614e29d4cf9908, kEcologyTones,  // Ecology Kit
     "44=s5=#s25=m4Rm#22=.=m=Ws3Rm#18=3#.=R3=2R2m#=3#12=s=mRm2=ms2=R=2m2=m"
     "Rm#s10=#m2WsRm#5=m=mRs2Rm#9=.=R5=R2=m2=m2=s3Rm#9=.=Rs6=2m2=m3=3Rm#9="
     ".6=3m4=m3=2R2m#9=.=m3=3m=2W2=om2=2R2m#9=.s#m=m2=m5=o3=R=m=s9=3.2#m2="
     "m4=2o=2m=#=.12=3.=#2R5=o=R2=.14=2.3=2Rm2o3=2Rm16=.=m=s=2R2=2m=s3Rm#"
     "13=.2=s2=2R2=m=s=3Rm#13=.5=2R3m3=2R2m#13=.=m3=R=m=#m2=R=2m#16=mR3m#="
     "g=mR3m#8=3#5=s5=#=g5=#s5=4#2e3=2.4=2.#2g5=4.2=#2f#=#ce2d6=2.#=g5=2."
     "2=2Gfb#4=ce3d4=2.#=g3=2.2#2=Gfb#4=.=c2e3d#=2.#=g3=.4=2fb#6=#b2c2e2d="
     "2.#=g=2.#=G2f2ba#8=2b2c2ed=.#=g=.2=2f2b2a#9=#=2b2c2e2#2=2#2f2b2a2#"
     "11=.3=3#e4=f#4=#9=.3=#=omo=pm=pmp2mp2=mo3=#3=2#=omp=momopm2=pmpmo=op"
     "m2ompo3#mp2mp2mpmp3mpmp2mp2mpmp3mp2mpm"},
};

std::uint64_t pixel_hash(const ToolbarPicture& picture) {
    std::uint64_t hash = 0xcbf29ce484222325;
    for (const std::uint32_t pixel : picture.pixels) {
        for (const int shift : {16, 8, 0}) {
            hash = (hash ^ ((pixel >> shift) & 0xff)) * 0x100000001b3;
        }
    }
    return hash;
}

// The tone of a drawing's letter; '=' has none.
const Tone* find_tone(const Drawing& drawing, char letter) {
    for (const Tones& tones : {Tones(kCommonTones), drawing.tones}) {
        const Tone* const found =
            std::find_if(tones.first, tones.last, [&](const Tone& tone) {
                return tone.letter == letter;
            });
        if (found != tones.last) {
            return found;
        }
    }
    return nullptr;
}

// The pixel of the picture made twice as large, whose first row is the
// second of the detailed picture's.
std::uint32_t enlarged_pixel(const ToolbarPicture& picture, int x, int y) {
    if (y < 1 || y > 2 * kToolbarPictureHeight) {
        return kFacePixel;
    }
    const std::uint32_t pixel =
        picture.pixels[static_cast<std::size_t>((y - 1) / 2 * picture.width +
                                                x / 2)];
    return pixel == kSilver ? kFacePixel : pixel;
}

} // namespace

ToolbarPicture detailed_toolbar_picture(const ToolbarPicture& picture) {
    ToolbarPicture result;
    if (picture.width != kToolbarPictureWidth ||
        picture.height != kBitmapHeight) {
        return result;
    }
    const std::uint64_t hash = pixel_hash(picture);
    const auto drawing = std::find_if(
        std::begin(kDrawings), std::end(kDrawings),
        [&](const Drawing& each) { return each.picture == hash; });
    if (drawing == std::end(kDrawings)) {
        return result;
    }
    result.width = kDetailedPictureSize;
    result.height = kDetailedPictureSize;
    int position = 0;
    int run = 0;
    for (const char letter : drawing->pixels) {
        if (letter >= '0' && letter <= '9') {
            run = run * 10 + (letter - '0');
            continue;
        }
        const Tone* const tone = find_tone(*drawing, letter);
        for (run = (std::max)(run, 1); run > 0; --run, ++position) {
            result.pixels.push_back(
                tone != nullptr
                    ? tone->colour
                    : enlarged_pixel(picture, position % kDetailedPictureSize,
                                     position / kDetailedPictureSize));
        }
    }
    return result;
}

} // namespace creatures1::ui
