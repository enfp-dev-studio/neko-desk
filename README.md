# Neko Desk

[한국어](#한국어) · [English](#english) · [日本語](#日本語)

macOS 13+ · Windows 10 (1809)+

## 한국어

타자를 치면 화면 한쪽의 고양이도 함께 쳐요. 천천히 치면 앉아서, 빨리 치면 엎드려서 눌러요. 손을 멈추면 마우스를 바라보고, 하품하다가 잠들어요. 고양이 공부방의 치즈가 먼저 나오고, 메뉴에서 러시안 블루와 랙돌도 부를 수 있어요. 아직 만드는 중이에요.

**받기** · 첫 버전을 준비하고 있어요. 나오면 [Releases](https://github.com/enfp-dev-studio/neko-desk/releases)에서 받을 수 있어요.

- 맥: 받은 파일을 열고 Neko Desk를 응용 프로그램 폴더로 끌어 넣어요. 앱을 열어 ‘허용하기’를 누르고, 시스템 설정의 ‘입력 모니터링’에서 Neko Desk를 켠 뒤 앱을 다시 열어요.
- 윈도: zip을 풀고 Neko Desk.exe를 열어요. ‘Windows의 PC 보호’ 창이 뜨면 ‘추가 정보’, ‘실행’을 차례로 눌러요. 돈을 내고 사는 서명 인증서가 없는 새 앱이라 나오는 경고예요.

**개인정보** · 어떤 키를 눌렀는지 읽는 앱이에요. 그래서 이렇게 지켜요.

- 친 글자는 잠깐 떠올랐다 사라지고, 마우스의 자리는 그 순간에만 써요. 둘 다 저장하거나 보내지 않아요.
- 컴퓨터에 남기는 건 오늘 키를 몇 번 눌렀는지와 앱 설정뿐이에요.
- 비밀번호 칸에서는 눈을 감고 아무것도 누르지 않아요. 앱이 비밀번호 칸이라고 알려 줄 때만 알아볼 수 있어요.
- 스스로 인터넷에 연결하지 않아요. 메뉴에서 고르면 브라우저를 열 뿐이에요.

**고양이들** · 휴대폰 앱 ‘고양이 공부방’에 사는 고양이들이에요. 러시안 블루와 랙돌은 휴대폰 앱에서 특별 상품(앱 내 구매)이에요. 그림은 AI 도구로 그렸어요.

## English

A cat in a corner of your screen types along with you, sitting while you type slowly and lying down when you type fast. Stop, and it watches the mouse, yawns and falls asleep. Cheese from Neko Study Room comes first; Russian Blue and Ragdoll can join from the menu. Work in progress.

**Download** · The first version is on its way. It will be under [Releases](https://github.com/enfp-dev-studio/neko-desk/releases).

- Mac: open the file and drag Neko Desk into the Applications folder. Open the app, click “Allow…”, turn on Neko Desk under Input Monitoring in System Settings, and reopen the app.
- Windows: unzip it and open Neko Desk.exe. If “Windows protected your PC” appears, click “More info”, then “Run anyway”. Windows shows this for new apps without a paid signing certificate.

**Privacy** · The app reads which key you press, so this is what it keeps to.

- What you type floats up for a moment and is gone, and where the mouse is matters only at that moment. Neither is ever saved or sent.
- Only today's number of key presses and the app's settings stay on your computer.
- In password fields the cats close their eyes and press nothing. They can only tell when an app says the field is for a password.
- It never goes online by itself. It only opens your browser when you pick that from the menu.

**The cats** · They live in the phone app Neko Study Room, where Russian Blue and Ragdoll are in-app purchases. The pictures were drawn with AI tools.

## 日本語

キーを打つと、画面のすみのねこもいっしょに打ちます。ゆっくり打つとすわって、速く打つとねそべって押します。手を止めると、マウスを目で追い、あくびをして眠ります。最初はねこの勉強部屋のチーズが出てきて、メニューからロシアンブルーとラグドールもよべます。まだ制作中です。

**ダウンロード** · 最初のバージョンを準備しています。公開したら[Releases](https://github.com/enfp-dev-studio/neko-desk/releases)から入手できます。

- Mac：ダウンロードしたファイルを開き、Neko Deskを「アプリケーション」フォルダへドラッグします。アプリを開いて「許可する」を押し、システム設定の「入力監視」でNeko Deskをオンにしてから、アプリを開き直します。
- Windows：zipを展開してNeko Desk.exeを開きます。「WindowsによってPCが保護されました」と出たら、「詳細情報」、「実行」の順に押してください。有料の署名証明書がない新しいアプリに出る警告です。

**プライバシー** · どのキーを押したかを読み取るアプリなので、次のことを守ります。

- 打った文字は少しのあいだ浮かんで消え、マウスの位置はその瞬間だけ使います。どちらも保存も送信もしません。
- パソコンに残るのは、今日キーを押した回数とアプリの設定だけです。
- パスワード欄では目を閉じて、何も押しません。アプリがパスワード欄だと知らせてくれるときだけ見分けられます。
- アプリが自分からインターネットにつなぐことはありません。メニューで選んだときにブラウザを開くだけです。

**ねこたち** · スマホアプリ「ねこの勉強部屋」に住んでいるねこたちです。ロシアンブルーとラグドールは、スマホアプリでは特別商品（アプリ内課金）です。イラストはAIツールで描きました。

## Build

```sh
./tests/run.sh
./build.sh                                      # macOS
cmake -S win -B build/win && cmake --build build/win --config Release   # Windows
```

## Origin and licences

This project began as a fork of [KuroCat](https://github.com/chanke17/KuroCat) (MIT, © 2026 chanke17); see [LICENSE](LICENSE).
The artwork is not covered by the MIT licence; see [assets/LICENSE-ART.md](assets/LICENSE-ART.md). It was drawn with AI tools.
Sounds are CC0 recordings; see [assets/sounds/SOURCES.md](assets/sounds/SOURCES.md).
