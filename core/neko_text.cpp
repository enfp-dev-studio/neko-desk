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
    // LETTERS
    {"친 글자 띄우기",
     "Show What You Type",
     "打った文字を浮かべる"},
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
     "Point your phone's camera here to get the app.\nRussian Blue and Ragdoll are in-app purchases there.",
     "スマホのカメラをかざすとアプリを入手できます。\nロシアンブルーとラグドールは特別商品（アプリ内課金）です。"},
    // PHONE_OPEN
    {"브라우저에서 열기",
     "Open in Browser",
     "ブラウザで開く"},
    // ABOUT_TAGLINE
    {"타자를 치면 고양이가 함께 꾹꾹이를 해요",
     "Cats that knead along while you type",
     "タイピングすると、ねこがいっしょにふみふみ"},
    // VERSION
    {"버전",
     "Version",
     "バージョン"},
    // ABOUT_PRIVACY
    {"친 글자는 잠깐 떠올랐다 사라지고, 마우스 자리는 고양이가 따라 하는 순간에만 써요. 둘 다 저장하거나 보내지 않아요. 남기는 건 오늘 키를 몇 번 눌렀는지뿐이에요. 비밀번호 칸이라고 앱이 알려 주면 눈을 감아요. 스스로 인터넷에 연결하지 않아요.",
     "What you type floats up for a moment and is gone, and where the mouse is matters only while the cats follow it. Neither is ever saved or sent; only today's number of key presses is kept. When an app says a field is for a password, the cats close their eyes. The app never goes online by itself.",
     "打った文字は少しのあいだ浮かんで消え、マウスの場所はねこがまねをする瞬間にだけ使います。どちらも保存も送信もしません。残すのは今日キーを押した回数だけです。アプリがパスワード欄だと知らせると、ねこは目を閉じます。自分からインターネットにつなぐこともありません。"},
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
    {"고양이가 따라서 꾹꾹이를 해요.\n\n• 끌면 원하는 곳으로 옮길 수 있어요\n• 문지르거나 누르면 좋아해요\n• 오른쪽 클릭하면 메뉴가 나와요. 세 마리까지 부르거나 끝낼 수 있어요",
     "The cat kneads along with you.\n\n• Drag it anywhere you like\n• Rub or click it to pet it\n• Right-click for the menu, to invite up to three cats or to quit",
     "ねこがいっしょにふみふみします。\n\n• ドラッグで好きな場所へ動かせます\n• なでたりクリックするとよろこびます\n• 右クリックでメニューが開きます。3匹までよんだり、終了したりできます"},
    // HELLO_OK
    {"좋아요",
     "Got It",
     "わかった"},
    // CLOSE
    {"닫기",
     "Close",
     "閉じる"},
    // ASK_TITLE
    {"고양이가 키 자리를 볼 수 있게 허락해 주세요",
     "Let the cats see which key goes down",
     "ねこにキーの場所を見せてください"},
    // ASK_BODY
    {"내가 칠 때마다 고양이도 같은 쪽 글쇠를 눌러요. 그러려면 macOS의 ‘입력 모니터링’ 허락이 필요해요.\n\n• 친 글자는 잠깐 떠올랐다 사라지고, 저장하거나 보내지 않아요\n• 비밀번호 칸에서는 눈을 감고 아무것도 누르지 않아요\n• 스스로 인터넷에 연결하지 않아요",
     "Each time you type, the cats press a key on the same side. For that, macOS asks you to allow Input Monitoring.\n\n• What you type floats up for a moment and is gone, never saved or sent\n• In password fields the cats close their eyes and press nothing\n• The app never goes online by itself",
     "あなたが打つたびに、ねこも同じ側のキーを押します。そのためにmacOSの「入力監視」の許可が必要です。\n\n• 打った文字は少しのあいだ浮かんで消え、保存も送信もしません\n• パスワード欄では目を閉じて、何も押しません\n• 自分からインターネットにつなぐことはありません"},
    // ALLOW
    {"허용하기",
     "Allow…",
     "許可する"},
    // LATER
    {"나중에",
     "Not Now",
     "あとで"},
    // SETTINGS_TITLE
    {"시스템 설정에서 Neko Desk를 켜 주세요",
     "Turn on Neko Desk in System Settings",
     "システム設定でオンにしてください"},
    // SETTINGS_BODY
    {"개인정보 보호 및 보안 → 입력 모니터링에서 Neko Desk를 켜면 돼요.\n\n켠 다음 앱을 다시 열면 고양이가 따라 누르기 시작해요. 켜지 않으면 여기서 쉬고 있어요.",
     "It is under Privacy & Security → Input Monitoring.\n\nTurn it on, then reopen the app and the cat starts pressing along. Without it the cat simply rests here.",
     "「プライバシーとセキュリティ」→「入力監視」でNeko Deskをオンにします。\n\nオンにしてからアプリを開き直すと、ねこがいっしょに押しはじめます。オンにしなければ、ここで休んでいます。"},
    // OPEN_SETTINGS
    {"설정 열기",
     "Open Settings",
     "設定を開く"},
    // REOPEN
    {"앱 다시 열기",
     "Reopen",
     "開き直す"},
    // ALLOW_MENU
    {"키 입력 허용하기…",
     "Allow Key Input…",
     "キー入力を許可する…"},
    // PRIVATE_NOW
    {"비밀번호 보호 중이라 눈을 감고 있어요",
     "Eyes Closed for Password Protection",
     "パスワード保護中なので目を閉じています"},
};
static_assert(sizeof kText / sizeof *kText == NK_TEXTS, "every text needs its words");
} // namespace

extern "C" int nk_language(const char *code) {
    if (!std::strncmp(code, "ko", 2)) return NK_KO;
    if (!std::strncmp(code, "ja", 2)) return NK_JA;
    return NK_EN;
}
extern "C" const char *nk_text(int language, int text) { return kText[text][language]; }
