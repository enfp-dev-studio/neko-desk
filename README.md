# Neko Desk

**타자를 치면 고양이 세 마리가 함께 꾹꾹이를 해요** · Three cats knead along while you type · タイピングすると、ねこ3匹がいっしょにふみふみ

고양이 공부방(Neko Study Room)의 치즈, 러시안 블루, 랙돌이 화면 한쪽 키보드 뒤에 앉아 있어요. 아직 만드는 중이에요.
Cheese, Russian Blue and Ragdoll from Neko Study Room sit behind a keyboard on your desktop. Work in progress.

- 친 키와 같은 자리를 고양이가 눌러요. 그래서 macOS의 ‘입력 모니터링’ 허락이 필요해요. The cats press the same spot you do, so macOS asks you to allow Input Monitoring.
- 친 글자는 잠깐 떠올랐다 사라지고, 마우스의 자리는 그 순간에만 써요. 둘 다 저장하거나 보내지 않아요. 남기는 건 하루에 키를 몇 번 눌렀는지뿐이에요. What you type floats up for a moment and is gone, and where the mouse is matters only at that moment. Neither is ever saved or sent. Only the number of key presses per day is kept.
- 비밀번호 칸에서는 눈을 감고 아무것도 누르지 않아요. In password fields the cats close their eyes and press nothing.
- 스스로 인터넷에 연결하지 않아요. It never goes online by itself.
- macOS 13+ · Windows 10 (1809)+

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
