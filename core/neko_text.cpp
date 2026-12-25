#include "neko.h"

#include <cstring>

namespace {
constexpr const char *kText[][NK_LANGUAGES] = {
    // CHEESE
    {"치즈",
     "Cheese",
     "チーズ"},
    // RUSSIAN
    {"러시안 블루",
     "Russian Blue",
     "ロシアンブルー"},
    // RAGDOLL
    {"랙돌",
     "Ragdoll",
     "ラグドール"},
    // CATS
    {"고양이 고르기",
     "Cats",
     "ねこを選ぶ"},
    // SIZE
    {"크기",
     "Size",
     "大きさ"},
    // SMALL
    {"작게",
     "Small",
     "小さい"},
    // NORMAL
    {"보통",
     "Normal",
     "ふつう"},
    // LARGE
    {"크게",
     "Large",
     "大きい"},
    // CLICK_THROUGH
    {"마우스가 통과하게 하기",
     "Let the Mouse Pass Through",
     "マウスを通りぬけさせる"},
    // HIDE_FULLSCREEN
    {"전체 화면 앱에서 숨기기",
     "Hide over Full-Screen Apps",
     "全画面のアプリではかくす"},
    // SOUND
    {"소리",
     "Sounds",
     "音"},
    // OPEN_AT_LOGIN
    {"컴퓨터 켤 때 함께 열기",
     "Open at Login",
     "コンピュータの起動時に開く"},
    // TODAY
    {"오늘 기록…",
     "Today's Kneads…",
     "今日の記録…"},
    // PHONE
    {"휴대폰에서도 같이…",
     "Cats on Your Phone…",
     "スマホでもいっしょに…"},
    // UPDATES
    {"새 버전 확인…",
     "Check for a New Version…",
     "新しいバージョンを確認…"},
    // ABOUT
    {"Neko Desk 정보…",
     "About Neko Desk…",
     "Neko Deskについて…"},
    // QUIT
    {"끝내기",
     "Quit Neko Desk",
     "終了"},
    // CARD_TITLE
    {"오늘 꾹꾹이",
     "Kneads today",
     "今日のふみふみ"},
    // CARD_UNIT
    {"번",
     "",
     "回"},
    // CARD_FOOT
    {"Neko Desk · 고양이 공부방의 고양이들",
     "Neko Desk · the cats of Neko Study Room",
     "Neko Desk · ねこの勉強部屋のねこたち"},
    // CARD_QR
    {"휴대폰에서도 만나요",
     "Meet them on your phone",
     "スマホでも会えます"},
    // SAVE
    {"그림으로 저장…",
     "Save Image…",
     "画像を保存…"},
    // COPY
    {"복사",
     "Copy",
     "コピー"},
    // COPIED
    {"복사했어요",
     "Copied",
     "コピーしました"},
    // PHONE_TITLE
    {"고양이 공부방에서 같이 공부해요",
     "Study with them in Neko Study Room",
     "ねこの勉強部屋でいっしょに勉強"},
    // PHONE_BODY
    {"휴대폰 카메라로 비추면 앱을 받을 수 있어요.\n러시안 블루와 랙돌은 휴대폰 앱에서 특별 상품(앱 내 구매)이에요.",
     "Point your phone's camera here to get the app.\nRussian Blue and Ragdoll are in-app purchases in the phone app.",
     "スマホのカメラをかざすとアプリを入手できます。\nロシアンブルーとラグドールは、スマホアプリでは特別商品（アプリ内課金）です。"},
    // PHONE_OPEN
    {"브라우저에서 열기",
     "Open in Browser",
     "ブラウザで開く"},
    // ABOUT_TAGLINE
    {"타자를 치면 고양이 세 마리가 함께 꾹꾹이를 해요",
     "Three cats knead along while you type",
     "タイピングすると、ねこ3匹がいっしょにふみふみ"},
    // VERSION
    {"버전",
     "Version",
     "バージョン"},
    // ABOUT_PRIVACY
    {"키를 누른 횟수만 세고, 어떤 키인지는 알지 못해요. 스스로 인터넷에 연결하지 않아요.",
     "It only counts key presses and never knows which key. It never goes online by itself.",
     "キーを押した回数だけを数え、どのキーかはわかりません。自分からインターネットにつなぐこともありません。"},
    // ABOUT_ART
    {"그림은 AI 도구로 그렸어요. 그림과 앱 이름의 권리는 enfpdev에 있어요. 울음과 골골 소리는 Freesound의 CC0 녹음이에요.",
     "The pictures were drawn with AI tools. The artwork and app name belong to enfpdev. Meows and purrs are CC0 recordings from Freesound.",
     "イラストはAIツールで描きました。イラストとアプリ名の権利はenfpdevにあります。鳴き声とゴロゴロ音はFreesoundのCC0録音です。"},
    // ABOUT_SOURCE
    {"이 앱은 KuroCat(MIT)을 고쳐 만들었어요. 오픈소스 고지:",
     "This app began as a fork of KuroCat (MIT). Open-source notice:",
     "このアプリはKuroCat（MIT）をもとに作りました。オープンソースの表示:"},
    // HELLO_TITLE
    {"아무 앱에서나 타자를 쳐 보세요",
     "Type in any app",
     "どのアプリでも、タイピングしてみて"},
    // HELLO_BODY
    {"고양이들이 따라서 꾹꾹이를 해요.\n\n• 끌면 원하는 곳으로 옮길 수 있어요\n• 문지르거나 누르면 좋아해요\n• 오른쪽 클릭하면 메뉴와 끝내기가 나와요",
     "The cats knead along with you.\n\n• Drag them anywhere you like\n• Rub or click a cat to pet it\n• Right-click for the menu and Quit",
     "ねこたちがいっしょにふみふみします。\n\n• ドラッグで好きな場所へ動かせます\n• なでたりクリックするとよろこびます\n• 右クリックでメニューと終了"},
    // HELLO_OK
    {"좋아요",
     "Got It",
     "わかった"},
    // CLOSE
    {"닫기",
     "Close",
     "閉じる"},
};
static_assert(sizeof kText / sizeof *kText == NK_TEXTS, "every text needs its words");
} // namespace

extern "C" int nk_language(const char *code) {
    if (!std::strncmp(code, "ko", 2)) return NK_KO;
    if (!std::strncmp(code, "ja", 2)) return NK_JA;
    return NK_EN;
}
extern "C" const char *nk_text(int language, int text) { return kText[text][language]; }
