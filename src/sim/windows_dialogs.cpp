// Requests and messages. The order of the elements is the order of creation and of drawing.
#include "sim/window_tables.h"

namespace pc2::sim::windows {
namespace {
constexpr Element kComputerPlayerStatusElements[] = {
    Picture{1065, 39, 332, "TRENNZEILE.spr"},
    Text{1097, 44, 5, Font::Times, placeholder(153), kBlack, Align::Centre, 190},
    Text{8012, 69, 79, Font::Verdana8, placeholder(154), kBlack, Align::Centre, 135},
    Picture{8013, 112, 43, "LOGORAHMEN_00.spr"},
    Picture{8015, 114, 45, "PLAYLOG_8_01_02.spr"},
    Button{8016, 84, 47, "PB22_00.spr", false},
    Button{8017, 160, 47, "PB24_00.spr", false},
    Text{8018, 93, 140, Font::Verdana8, placeholder(155), kBlack, Align::Left, 0, -1},
    Button{8019, 65, 135, "PB14_00.spr"},
    Text{8020, 63, 223, Font::Verdana8, placeholder(156), kBlack, Align::Centre, 150},
    Slider{8021, 77, 243, 140, "SL02_00.spr", {0x0000ff, 0x00ffff, 0x00ff00}, 0},
    Input{8022, 99, 193, Font::Verdana8, "1000000", 75, {0x505050, 0x0000ff, 0x00ffff, 0x6d0000}},
    Button{8023, 68, 187, "PB22_00.spr", false},
    Button{8024, 174, 188, "PB24_00.spr", false},
    Text{8025, 69, 175, Font::Verdana8, placeholder(157), kBlack, Align::Left, -1, -1},
    TextButton{8026, 52, 305, Font::Verdana8, placeholder(158), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    TextButton{8027, 145, 306, Font::Verdana8, placeholder(159), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    Text{8028, 60, 98, Font::Verdana8, placeholder(160), kBlack, Align::Left, 0, -1},
    Text{8029, 60, 114, Font::Verdana8, placeholder(161), kBlack, Align::Left, 0, -1},
    Text{8030, 179, 99, Font::Verdana8, "9", 0x0000ff, Align::Left, 20, -1},
    Text{8031, 179, 114, Font::Verdana8, "9", 0x0000ff, Align::Left, 20, -1},
    TextButton{8032, 99, 346, Font::Verdana8, placeholder(162), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    Text{8033, 66, 260, Font::Verdana8, placeholder(163), kBlack, Align::Centre, 150},
    Slider{8034, 80, 280, 140, "SL02_00.spr", {0x0000ff, 0x00ffff, 0x00ff00}, 0},
};
constexpr Element kMissionNotFulfilledElements[] = {
    Text{1001, 14, 27, Font::Verdana16, phrase(2124), kBlack, Align::Centre, 400},
    TextButton{1016, 172, 68, Font::Verdana8, phrase(2084), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    Text{1017, 16, 13, Font::Verdana10, phrase(2154), kBlack, Align::Centre, 400, 54, 2},
};
constexpr Element kConfirmEndGameElements[] = {
    Picture{1065, 39, 332, "TRENNZEILE.spr"},
    Text{1069, 44, 5, Font::Times, phrase(2165), kBlack, Align::Centre, 190},
    Text{1071, 50, 38, Font::Verdana12, placeholder(164), kBlack, Align::Centre, 180, 290, 2},
    TextButton{1072, 48, 347, Font::Verdana8, phrase(1733), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    TextButton{1073, 142, 347, Font::Verdana8, phrase(2080), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
};
constexpr Element kRequestElements[] = {
    Picture{1069, 57, 222, "RAHMEN01.spr"},
    Picture{1065, 39, 332, "TRENNZEILE.spr"},
    Text{1071, 44, 5, Font::Times, phrase(1844), kBlack, Align::Centre, 190},
    Text{1073, 50, 38, Font::Verdana10, placeholder(165), kBlack, Align::Centre, 180, 125, 2},
    Slider{1070, 66, 191, 150, "SLHOR01_00.spr", {0x000000, 0x000000, 0x000000}, 0},
    TextButton{1076, 48, 347, Font::Verdana8, phrase(1733), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    TextButton{1077, 142, 347, Font::Verdana8, phrase(2080), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    Input{1078, 61, 232, Font::Verdana10, placeholder(166), 160, {0x000000, 0x000000, 0x868686, 0x0000ff}},
    Input{1079, 91, 233, Font::Verdana10, placeholder(166), 100, {0x000000, 0x000000, 0x868686, 0x0000ff}},
};
constexpr Element kHelpTopicElements[] = {
    Picture{1065, 39, 332, "TRENNZEILE.spr"},
    Text{1067, 43, 5, Font::Times, placeholder(167), kBlack, Align::Centre, 190},
    Text{1068, 50, 38, Font::Verdana7, placeholder(168), kBlack, Align::Left, 160, 290, 3},
    TextButton{1070, 142, 347, Font::Verdana8, phrase(2271), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    Button{8001, 11, -1, "HILFEBUTTONOFFSNIP_00.spr"},
    Slider{8002, 220, 64, 265, "SL01_00.spr", {0x000000, 0x000000, 0x000000}, 0, true},
};
constexpr Element kChooseFromListElements[] = {
    Button{1092, 47, 56, "TABPB01__00.spr"},
    Button{1093, 47, 77, "TABPB01__00.spr"},
    Button{1094, 47, 98, "TABPB01__00.spr"},
    Button{1095, 47, 119, "TABPB01__00.spr"},
    Button{1096, 47, 140, "TABPB01__00.spr"},
    Button{1097, 47, 161, "TABPB01__00.spr"},
    Button{1098, 47, 182, "TABPB01__00.spr"},
    Button{1099, 47, 203, "TABPB01__00.spr"},
    Picture{1065, 39, 332, "TRENNZEILE.spr"},
    Text{1088, 44, 5, Font::Times, phrase(2039), kBlack, Align::Centre, 190},
    Text{1089, 50, 38, Font::Verdana10, placeholder(169), kBlack, Align::Left, 180},
    Slider{1069, 220, 64, 265, "SL01_00.spr", {0x000000, 0x000000, 0x000000}, 0, true},
    TextButton{1091, 48, 347, Font::Verdana8, phrase(1733), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    Button{1100, 47, 224, "TABPB01__00.spr"},
    Button{1101, 47, 245, "TABPB01__00.spr"},
    Button{1102, 47, 266, "TABPB01__00.spr"},
    Button{1103, 47, 287, "TABPB01__00.spr"},
    Button{1104, 47, 308, "TABPB01__00.spr"},
    Text{1105, 50, 59, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1106, 50, 80, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1107, 50, 101, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1108, 50, 122, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1109, 50, 143, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1110, 50, 164, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1111, 50, 185, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1112, 50, 206, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1113, 50, 227, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1114, 50, 248, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1115, 50, 269, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1116, 50, 290, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
    Text{1117, 50, 311, Font::Verdana10, placeholder(26), kBlack, Align::Left, 155},
};
constexpr Element kMissionTextElements[] = {
    TextButton{1075, 492, 141, Font::Verdana8, placeholder(170), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    Text{1081, 62, 37, Font::Verdana8, placeholder(171), kBlack, Align::Left, 515, 121},
    Text{1082, 61, 14, Font::Verdana12, placeholder(172), kBlack, Align::Left, 500, -1},
    Picture{1112, 22, 56, "NEWSCHUTZ.spr"},
    Picture{1121, 22, 90, "NEWSCHUTZ.spr"},
    Picture{1128, 22, 124, "NEWSCHUTZ.spr"},
    Picture{1130, 16, 11, "RB02X_FILIALE.spr"},
};
constexpr Element kMissionOfferElements[] = {
    Picture{1065, 39, 332, "TRENNZEILE.spr"},
    Text{1069, 44, 5, Font::Times, phrase(2057), kBlack, Align::Centre, 190},
    Text{1071, 50, 38, Font::Verdana7, placeholder(173), kBlack, Align::Left, 180, 100, 3},
    TextButton{1072, 48, 347, Font::Verdana8, phrase(1734), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    TextButton{1073, 142, 347, Font::Verdana8, phrase(2080), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
    Text{1074, 50, 141, Font::Verdana7, phrase(1770), 0xce0000, Align::Left, 180, -1, 3},
    Text{1075, 50, 205, Font::Verdana7, phrase(1804), 0xce0000, Align::Left, 180, -1, 3},
    Text{1076, 50, 269, Font::Verdana7, phrase(2261), 0xce0000, Align::Left, 180, -1, 3},
    Text{1077, 50, 314, Font::Verdana7, phrase(2072), kBlack, Align::Left, 180, -1, 3},
    Text{1078, 62, 154, Font::Verdana7, placeholder(174), kBlack, Align::Left, 170, 50, 3},
    Text{1079, 62, 218, Font::Verdana7, placeholder(175), kBlack, Align::Left, 170, 50, 3},
    Text{1080, 62, 281, Font::Verdana7, phrase(1863), kBlack, Align::Left, 170, -1, 3},
    Text{1081, 61, 294, Font::Verdana7, placeholder(176), 0x0000ff, Align::Right, 170, -1, 3},
};
constexpr Element kMessageElements[] = {
    Picture{1065, 39, 332, "TRENNZEILE.spr"},
    Text{1067, 44, 5, Font::Times, phrase(2046), kBlack, Align::Centre, 190},
    Text{1068, 50, 38, Font::Verdana11, placeholder(177), kBlack, Align::Centre, 180, 290, 2},
    TextButton{1070, 142, 347, Font::Verdana8, phrase(2080), "TEXTPB01__00.spr", kBlack, Align::Centre, 84, -2},
};
constexpr Element kChooseTownElements[] = {
    Slider{1000, 184, 65, 75, "SL01_00.spr", {0x000000, 0x000000, 0x000000}, 0, true},
    Text{1001, 23, 3, Font::Times, phrase(2178), kBlack, Align::Centre, 160},
    Text{1002, 19, 34, Font::Verdana8, phrase(2264), kBlack, Align::Centre, 160},
    Button{1003, 39, 51, "TABPB02__00.spr"},
    Button{1004, 39, 72, "TABPB02__00.spr"},
    Button{1005, 39, 114, "TABPB02__00.spr"},
    Button{1006, 39, 93, "TABPB02__00.spr"},
    Button{1007, 39, 135, "TABPB02__00.spr"},
    Text{1008, 44, 54, Font::Verdana8, placeholder(178), kBlack, Align::Left, 120},
    Text{1009, 44, 75, Font::Verdana8, placeholder(178), kBlack, Align::Left, 120},
    Text{1010, 44, 96, Font::Verdana8, placeholder(178), kBlack, Align::Left, 120},
    Text{1011, 44, 117, Font::Verdana8, placeholder(178), kBlack, Align::Left, 120},
    Text{1012, 44, 138, Font::Verdana8, placeholder(178), kBlack, Align::Left, 120},
};
constexpr Element kPleaseWaitElements[] = {
    Slider{1015, 19, 70, 400, "SC_00.spr", {0x0000ff, 0x00ffff, 0x00ff00}, 1},
    Text{1001, 16, 23, Font::Verdana16, phrase(1818), kBlack, Align::Centre, 400},
};
constexpr Element kPleaseWaitWithProgressElements[] = {
    Text{1001, 16, 15, Font::Verdana8, phrase(1818), kBlack, Align::Centre, 400, 49, 2},
    TextButton{1016, 144, 70, Font::Verdana8, placeholder(192), "TEXTPB01__00.spr", kBlack, Align::Centre, 140, -2},
    TextButton{1017, 61, 70, Font::Verdana8, placeholder(192), "TEXTPB01__00.spr", kBlack, Align::Centre, 140, -2},
    TextButton{1018, 223, 70, Font::Verdana8, placeholder(192), "TEXTPB01__00.spr", kBlack, Align::Centre, 140, -2},
};
} // namespace
constinit const Layout kComputerPlayerStatus{561, 218, "SUBMENUE.spr", kComputerPlayerStatusElements};
constinit const Layout kMissionNotFulfilled{187, 248, "PE_RQ_LOADING.spr", kMissionNotFulfilledElements};
constinit const Layout kConfirmEndGame{561, 218, "SUBMENUE.spr", kConfirmEndGameElements};
constinit const Layout kRequest{561, 218, "SUBMENUE.spr", kRequestElements};
constinit const Layout kHelpTopic{561, 218, "SUBMENUE.spr", kHelpTopicElements};
constinit const Layout kChooseFromList{561, 218, "SUBMENUE.spr", kChooseFromListElements};
constinit const Layout kMissionText{0, 0, "RQ_MISSION.spr", kMissionTextElements};
constinit const Layout kMissionOffer{561, 218, "SUBMENUE.spr", kMissionOfferElements};
constinit const Layout kMessage{561, 218, "SUBMENUE.spr", kMessageElements};
constinit const Layout kChooseTown{598, 0, "STADTUEBERL01.spr", kChooseTownElements};
constinit const Layout kPleaseWait{187, 248, "PE_RQ_LOADING.spr", kPleaseWaitElements};
constinit const Layout kPleaseWaitWithProgress{187, 248, "PE_RQ_LOADING.spr", kPleaseWaitWithProgressElements};
} // namespace pc2::sim::windows
