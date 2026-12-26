#!/usr/bin/env python3
"""Writes the introduction page in three languages, and the link that sends a phone to its store.
Usage: make_site.py <folder>. Everything comes from site/ and assets/; the pages load nothing from other places."""
import html, shutil, struct, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HOME = "https://enfp-dev-studio.github.io/neko-desk/"
CODE = "https://github.com/enfp-dev-studio/neko-desk"
FILES = CODE + "/releases/latest/download/"
NAMES = {"ko": "한국어", "en": "English", "ja": "日本語"}

WORDS = {
    "title": ["Neko Desk · 내가 친 키를 고양이 세 마리가 따라 눌러요", "Neko Desk · Three cats press the keys you type",
              "Neko Desk · 打ったキーを、ねこ3匹がいっしょに押すよ"],
    "line": ["내가 친 키를|고양이 세 마리가|따라 눌러요", "Three cats press|the keys you type", "打ったキーを、|ねこ3匹が|いっしょに押すよ"], # | may start a new line
    "from": ["고양이 공부방의 치즈, 러시안 블루, 랙돌이 컴퓨터 화면 한쪽에 놀러 왔어요.",
             "Cheese, Russian Blue and Ragdoll from Neko Study Room, visiting a corner of your screen.",
             "ねこの勉強部屋のチーズ、ロシアンブルー、ラグドールが、パソコンの画面のすみに遊びに来ました。"],
    "film": ["키보드 위에서 친 키를 따라 누르는 고양이 세 마리", "Three cats pressing keys on a small keyboard as someone types",
             "小さなキーボードの上で、打ったキーを押す3匹のねこ"],
    "mac": ["맥용 받기", "Download for Mac", "Mac版をダウンロード"],
    "mac_needs": ["macOS 13 이상", "macOS 13 or later", "macOS 13以降"],
    "windows": ["윈도용 받기", "Download for Windows", "Windows版をダウンロード"],
    "windows_needs": ["Windows 10·11, 64비트", "Windows 10 and 11, 64-bit", "Windows 10・11（64ビット）"],
    "do": ["고양이들이 하는 일", "What the cats do", "ねこたちがすること"],
    "press": ["함께 눌러요", "Press along", "いっしょに押す"],
    "press_more": ["고양이마다 글쇠가 세 개예요. 세 마리면 글쇠 아홉 개가 키보드의 자리를 나눠 맡아서, 왼쪽을 치면 왼쪽 글쇠를, 오른쪽을 치면 오른쪽 글쇠를 눌러요. 천천히 치면 앉아서, 빨리 치면 엎드려서요. 친 글자는 잠깐 떠올라요.",
                   "Each cat has three keys. With three cats, nine keys share out your keyboard: type on the left and they press on the left, type on the right and they press on the right, sitting while you type slowly, lying down when you type fast. The letter floats up for a moment.",
                   "1匹にキーが3つ。3匹なら9つのキーでキーボードを分け合い、左のほうを打つと左のキーを、右のほうを打つと右のキーを押します。ゆっくり打つとすわって、速く打つとねそべって。打った文字が少しのあいだ浮かびます。"],
    "rest": ["쉬고, 자고, 깨요", "Rest, nap and wake", "休んで、寝て、起きる"],
    "rest_more": ["손을 멈추면 마우스를 눈으로 좇고, 하품하다가 하나씩 잠들어요. 다시 치면 깨어나 함께 쳐요.",
                  "Stop typing and they watch the mouse, yawn and doze off one by one. Type again and they wake up and join in.",
                  "手を止めると、マウスを目で追い、あくびをして、1匹ずつ眠ります。また打つと、起きていっしょに打ちます。"],
    "pet": ["쓰다듬으면 좋아해요", "Love being petted", "なでるとよろこぶ"],
    "pet_more": ["마우스로 문지르면 웃어요. 끌면 원하는 곳으로 옮길 수 있어요. 처음에는 치즈가 나오고, 오른쪽 클릭하면 나오는 메뉴에서 세 마리까지 부르거나 끝낼 수 있어요.",
                 "Rub a cat with the mouse and it smiles. Drag them anywhere. Cheese comes first; right-click for the menu to invite up to three cats, or to quit.",
                 "マウスでなでると笑います。ドラッグで好きな場所へ動かせます。最初はチーズが出てきて、右クリックのメニューから3匹までよんだり、終了したりできます。"],
    "privacy": ["어떤 키를 눌렀는지 읽어요. 그래서 먼저 말씀드려요.", "The app reads which key you press. So we say this first.",
                "どのキーを押したかを読み取ります。だから、先にお伝えします。"],
    "p_moment": ["친 글자는 잠깐 떠올랐다 사라지고, 마우스의 자리는 그 순간 고양이를 움직이는 데만 써요. 저장하거나 보내지 않아요.",
                 "What you type floats up for a moment and is gone, and where the mouse is only moves a cat at that moment. Neither is ever saved or sent.",
                 "打った文字は少しのあいだ浮かんで消え、マウスの位置はその瞬間にねこを動かすためだけに使います。保存も送信もしません。"],
    "p_count": ["컴퓨터에 남기는 건 오늘 키를 몇 번 눌렀는지와 앱 설정뿐이에요.",
                "Only today's number of key presses and the app's settings stay on your computer.",
                "パソコンに残るのは、今日キーを押した回数とアプリの設定だけです。"],
    "p_online": ["앱은 스스로 인터넷에 연결하지 않아요. 메뉴에서 고르면 브라우저를 열 뿐이에요.",
                 "The app never goes online by itself. It only opens your browser when you pick that from the menu.",
                 "アプリが自分からインターネットにつなぐことはありません。メニューで選んだときにブラウザを開くだけです。"],
    "p_password": ["비밀번호 칸에서는 눈을 감고 아무것도 누르지 않아요. 앱이 비밀번호 칸이라고 알려 줄 때만 알아볼 수 있어서, 일부 터미널처럼 알려 주지 않는 곳에서는 평소처럼 눌러요. 그때도 저장하거나 보내지 않아요.",
                   "In password fields the cats close their eyes and press nothing. They can only tell when an app says the field is for a password; where it does not, as in some terminals, they press as usual. Even then nothing is saved or sent.",
                   "パスワード欄では目を閉じて、何も押しません。アプリがパスワード欄だと知らせてくれるときだけ見分けられます。一部のターミナルのように知らせない場所では、いつもどおり押します。そのときも保存や送信はしません。"],
    "p_code": ["코드가 모두 공개되어 있어서 누구나 확인할 수 있어요.", "All of the code is public, so anyone can check.",
               "コードはすべて公開しているので、だれでも確認できます。"],
    "see_code": ["코드 보기", "See the code", "コードを見る"],
    "first": ["처음 켤 때", "Opening it for the first time", "はじめて開くとき"],
    "on_mac": ["맥", "Mac", "Mac"],
    "mac_steps": [["받은 파일을 열고 Neko Desk를 응용 프로그램 폴더로 끌어 넣어요.",
                   "앱을 열면 ‘입력 모니터링’ 허락이 왜 필요한지 알려 드려요. ‘허용하기’를 누르세요.",
                   "시스템 설정에서 Neko Desk를 켜고 앱을 다시 열면 고양이가 따라 누르기 시작해요."],
                  ["Open the file and drag Neko Desk into the Applications folder.",
                   "The app explains why it needs Input Monitoring. Click “Allow…”.",
                   "Turn on Neko Desk in System Settings and reopen the app. The cat starts pressing along."],
                  ["ダウンロードしたファイルを開き、Neko Deskを「アプリケーション」フォルダへドラッグします。",
                   "アプリを開くと「入力監視」の許可が必要な理由を説明します。「許可する」を押してください。",
                   "システム設定でNeko Deskをオンにしてアプリを開き直すと、ねこがいっしょに押しはじめます。"]],
    "on_windows": ["윈도", "Windows", "Windows"],
    "windows_steps": [["zip을 풀고 Neko Desk.exe를 열어요. 설치할 것은 없어요.",
                       "‘Windows의 PC 보호’ 창이 뜨면 ‘추가 정보’를 누르고 ‘실행’을 누르세요. 돈을 내고 사는 서명 인증서가 없는 새 앱이라 나오는 경고예요.",
                       "작업 표시줄 오른쪽 아이콘에서 메뉴를 열 수 있어요."],
                      ["Unzip it and open Neko Desk.exe. There is nothing to install.",
                       "If “Windows protected your PC” appears, click “More info”, then “Run anyway”. Windows shows this for new apps without a paid signing certificate.",
                       "The menu is behind the icon at the right end of the taskbar."],
                      ["zipを展開してNeko Desk.exeを開きます。インストールは不要です。",
                       "「WindowsによってPCが保護されました」と出たら、「詳細情報」、「実行」の順に押してください。有料の署名証明書がない新しいアプリに出る警告です。",
                       "タスクバーの右側のアイコンからメニューを開けます。"]],
    "phone": ["휴대폰에서는 같이 공부해요", "On your phone, study with them", "スマホでは、いっしょに勉強"],
    "phone_more": ["이 고양이들은 휴대폰 앱 ‘고양이 공부방’에 살아요. 휴대폰 카메라로 비추면 앱을 받을 수 있어요.",
                   "These cats live in the phone app Neko Study Room. Point your phone's camera here to get it.",
                   "このねこたちは、スマホアプリ「ねこの勉強部屋」に住んでいます。カメラをかざすとアプリを入手できます。"],
    "phone_note": ["러시안 블루와 랙돌은 휴대폰 앱에서 특별 상품(앱 내 구매)이에요.",
                   "Russian Blue and Ragdoll are in-app purchases in the phone app.",
                   "ロシアンブルーとラグドールは、スマホアプリでは特別商品（アプリ内課金）です。"],
    "phone_open": ["앱 보러 가기", "See the app", "アプリを見る"],
    "qr": ["고양이 공부방 받는 곳으로 가는 QR 코드", "QR code to get Neko Study Room", "ねこの勉強部屋を入手するQRコード"],
    "art": ["그림은 AI 도구로 그렸어요. 그림과 앱 이름의 권리는 enfpdev에 있어요.",
            "The pictures were drawn with AI tools. The artwork and app name belong to enfpdev.",
            "イラストはAIツールで描きました。イラストとアプリ名の権利はenfpdevにあります。"],
    "origin": ["이 앱은 KuroCat(MIT, © 2026 chanke17)을 고쳐 만들었어요.", "This app began as a fork of KuroCat (MIT, © 2026 chanke17).",
               "このアプリはKuroCat（MIT、© 2026 chanke17）をもとに作りました。"],
    "licence": ["오픈소스 고지", "Open-source notice", "オープンソースの表示"],
}

PAGE = """<!doctype html>
<html lang="{lang}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title>
<meta name="description" content="{from}">
<link rel="canonical" href="{home}{lang}/">
{alternates}
<meta property="og:type" content="website">
<meta property="og:title" content="{title}">
<meta property="og:description" content="{from}">
<meta property="og:url" content="{home}{lang}/">
<meta property="og:image" content="{home}card.png">
<meta name="twitter:card" content="summary_large_image">
<link rel="icon" href="../icon.png">
<link rel="stylesheet" href="../style.css">
</head>
<body>
<header>
  <a class="name" href="./"><img src="../icon.png" alt="" width="36" height="36">Neko Desk</a>
  <nav aria-label="Language">{languages}</nav>
</header>
<main>
  <section class="hero">
    <h1>{lines}</h1>
    <p>{from}</p>
    <div class="film"><video src="../cats.mp4" poster="../cats.png" width="{film_w}" height="{film_h}" autoplay muted loop playsinline aria-label="{film}"></video></div>
    <div class="keys">
      <a class="key cheese" href="{files}Neko-Desk.dmg"><b>{mac}</b><small>{mac_needs}</small></a>
      <a class="key ragdoll" href="{files}Neko-Desk-Windows.zip"><b>{windows}</b><small>{windows_needs}</small></a>
    </div>
  </section>
  <section class="privacy">
    <h2>{privacy}</h2>
    <ul><li>{p_moment}</li><li>{p_count}</li><li>{p_online}</li><li>{p_password}</li><li>{p_code} <a href="{code}">{see_code}</a></li></ul>
  </section>
  <section>
    <h2>{do}</h2>
    <div class="three">
      <article><img src="../cheese.png" alt=""><h3>{press}</h3><p>{press_more}</p></article>
      <article><img src="../russian.png" alt=""><h3>{rest}</h3><p>{rest_more}</p></article>
      <article><img src="../ragdoll.png" alt=""><h3>{pet}</h3><p>{pet_more}</p></article>
    </div>
  </section>
  <section>
    <h2>{first}</h2>
    <div class="two">
      <article><h3>{on_mac}</h3><ol>{mac_steps}</ol></article>
      <article><h3>{on_windows}</h3><ol>{windows_steps}</ol></article>
    </div>
  </section>
  <section class="phone">
    <img class="qr" src="../qr.png" alt="{qr}" width="180" height="180">
    <div><h2>{phone}</h2><p>{phone_more}</p><p class="small">{phone_note}</p><a class="key russian" href="../app/?m=page"><b>{phone_open}</b></a></div>
  </section>
</main>
<footer><p>{art}</p><p>{origin} <a href="{code}/blob/main/LICENSE">{licence}</a></p><p>© 2026 enfpdev</p></footer>
</body>
</html>
"""

media = [*(ROOT / "site" / n for n in ("cats.mp4", "cats.png", "card.png", "cheese.png", "russian.png", "ragdoll.png")),
         ROOT / "assets/icon/app-1024.png", ROOT / "assets/qr-app.png"]
if missing := [str(f.relative_to(ROOT)) for f in media if not f.exists()]:
    sys.exit("missing " + ", ".join(missing))
film_w, film_h = struct.unpack(">II", (ROOT / "site/cats.png").read_bytes()[16:24])  # its first picture is as large as the film

out = Path(sys.argv[1])
shutil.copytree(ROOT / "site", out, dirs_exist_ok=True)
shutil.copy(ROOT / "assets/icon/app-1024.png", out / "icon.png")
shutil.copy(ROOT / "assets/qr-app.png", out / "qr.png")
for i, lang in enumerate(NAMES):
    words = {k: html.escape(v[i]) if isinstance(v[i], str) else "".join(f"<li>{html.escape(s)}</li>" for s in v[i]) for k, v in WORDS.items()}
    words["lines"] = ("" if lang == "ja" else " ").join(f"<span>{part}</span>" for part in words["line"].split("|"))
    alternates = "\n".join(f'<link rel="alternate" hreflang="{l}" href="{HOME}{l}/">' for l in NAMES)
    languages = "".join(f'<a href="../{l}/" lang="{l}"' + (' aria-current="page"' if l == lang else "") + f">{n}</a>" for l, n in NAMES.items())
    (out / lang).mkdir(exist_ok=True)
    (out / lang / "index.html").write_text(PAGE.format(lang=lang, home=HOME, code=CODE, files=FILES, alternates=alternates, languages=languages,
                                                       film_w=film_w, film_h=film_h, **words), encoding="utf-8")
