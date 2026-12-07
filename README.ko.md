# 모니터별 Alt+Tab (Bloom 애드온)

[English](README.md)

모니터가 여럿일 때 Windows는 Alt+Tab 창을 주 모니터에 띄우고 모든 모니터의 창을 보여 줍니다. [Bloom](https://github.com/hyeon1035298/Bloom) 런처용 이 애드온은 Alt+Tab 창을 마우스 커서가 있는 모니터에 띄우고, 그 모니터의 창만 보여 줍니다. Win+Alt+Tab도 같습니다.

Windows 전환기 대신 이 애드온이 Bloom 모양(Bloom의 색과 강조색, Bloom을 따르는 라이트·다크와 유리 효과, Bloom의 G2 모서리 판)으로 그리는 전환기를 쓸 수도 있습니다. 창 미리보기 방식과 앱 아이콘 방식이 있고, 둘 다 크기와 창 이름 보이기를 고릅니다.

모니터 기능은 L3r0y와 Michael Maltsev가 만든 Windhawk 모드 [Alt+Tab per monitor](https://github.com/ramensoftware/windhawk-mods/blob/main/mods/alt-tab-per-monitor.wh.cpp)를 Windhawk 없이 돌린 것입니다. `mod/alt-tab-per-monitor.wh.cpp`는 원본 그대로이고, `mod/bloom-alt-tab.wh.cpp`는 이 애드온의 코드로 원본을 포함해 설정을 Bloom 설정 화면용 묶음으로 나누고 애드온의 전환기를 더합니다. [PillTaskbar](https://github.com/hyeon1035298/PillTaskbar_BloomAddon)의 애드온 런타임과 호스트가 이것을 탐색기에 올립니다.

## 필요한 것

- Windows 11, 64비트(모드는 Windows 10도 지원하지만 이 애드온은 Windows 11에서만 써 봤습니다)
- Bloom 0.19.0 이상
- 처음 켤 때 인터넷 연결(Microsoft 기호 파일을 받아 필요한 위치만 남깁니다)
- Windhawk를 쓴다면 거기서 같은 모드 끄기(켜져 있으면 이 애드온이 시작하지 않고 Bloom에 "Windhawk에서 켜져 있음"이 보입니다)

## 설치

1. [Releases](https://github.com/hyeon1035298/AltTabPerMonitor_BloomAddon/releases)에서 `AltTabPerMonitor_BloomAddon-<버전>.zip`을 받습니다.
2. `%LOCALAPPDATA%\Bloom\user-addons\alt-tab-per-monitor\`에 풉니다. 폴더 이름은 `alt-tab-per-monitor`여야 합니다.
3. Bloom을 다시 시작하고 설정 › 애드온에서 "모니터별 Alt+Tab"을 켭니다.

## 설정

Bloom 설정 › 애드온 › 모니터별 Alt+Tab 화면에서 바꾸며 바로 적용됩니다.

- 전환기: 표시 방식(Windows 기본 / Bloom 미리보기 / Bloom 아이콘), 크기(작게·보통·크게·아주 크게, 기본 보통. 아이콘은 32·48·64·96픽셀, 미리보기는 높이 104·144·192·256픽셀, 창 이름 글자는 11·12·14·16픽셀), 창 이름(보이지 않음 / 고른 창만 / 모두, 기본 고른 창만). 크기와 창 이름은 Bloom 미리보기와 Bloom 아이콘이 함께 씁니다.
- 모니터: Alt+Tab과 Win+Alt+Tab 각각 나타날 모니터와 보일 창. 기본값은 둘 다 "커서가 있는 모니터에, 그 모니터의 창만"입니다(원래 모드는 Win+Alt+Tab이 주 모니터, 모든 창).
- 두 방식의 테마와 유리 효과는 Bloom 설정을 따릅니다. 강조색은 Bloom에서 고른 색(설정 › 일반 › 모양 › 색)을 Bloom의 `settings.json`에서 읽어 Bloom과 같은 라이트·다크 쌍으로 쓰며, 바꾸면 다음 Alt+Tab부터 보입니다. Bloom 설정이 없으면 Windows 강조색을 씁니다.
- Bloom의 스타일을 이슬로 바꾸면(설정 › 일반 › 모양 › 스타일, 같은 파일의 `uiStyle`) 두 방식 모두 다음 Alt+Tab부터 이슬 모양으로 그립니다. 모서리가 한 값인 젖빛 유리 판에 어두운 바깥 선, 위가 밝은 테두리 빛, 부드러운 그림자가 붙고, 고른 창은 밝게 올라온 사각 위에 놓입니다. 유리 효과가 켜져 있으면(Windows 11 22H2부터) 판 뒤가 흐리게 비치고, 아니면 판이 꽉 칠해집니다. 아이콘 전환기에서는 이 사각이 강조색 윤곽을 대신하고, 창 미리보기에서는 사각 안쪽에 강조색 윤곽이 그대로 남습니다.

키와 값은 [README.md](README.md#settings)의 표에 있습니다. 1.2.1-3까지는 모니터 키 4개에 `monitor.`가 붙지 않았으므로, 업데이트 뒤 설정 화면에서 다시 골라 주세요.

### 애드온의 전환기

창 미리보기나 아이콘 전환기를 고르면 탐색기 안의 저수준 키보드 훅으로 Alt+Tab, Alt+Shift+Tab, Win+Alt+Tab을 받습니다. Alt를 누른 채 Tab, Shift+Tab, 화살표로 옮기고, Enter나 스페이스로 바로 넘어가고, Esc로 닫고, 클릭으로 고릅니다. Alt를 떼면 고른 창으로 넘어갑니다. Ctrl+Alt+Tab은 Windows 그대로입니다. 마우스를 올린 창에는 닫기 버튼이 뜹니다. 이 버튼을 누르거나 창을 우클릭하거나 Delete를 누르면(고른 창) 작업 표시줄의 "창 닫기"처럼 그 창을 닫으므로, 저장하지 않은 작업이 있는 프로그램은 먼저 묻습니다. 창이 실제로 닫히면 전환기에서 빠집니다. 창은 Windows 전환기처럼 마지막으로 쓴 창부터 나열하며, '항상 위에' 창도 마찬가지입니다. 전환기를 켠 동안 앞에 온 창을 기억하고, 그 뒤로 앞에 온 적 없는 창은 화면에 겹친 순서대로 뒤에 놓입니다. 두 방식 모두 투명한 창 위에 Bloom의 G2 모서리 판을 직접 그리고, 유리 효과를 켜면 판 뒤가 살짝 비칩니다. 창 미리보기는 Windows가 그리는 DWM 썸네일(실시간 창 모습)이라 미리보기 모서리는 각지고, 썸네일을 주지 않는 창(일부 최소화 창)은 아이콘으로 보입니다. 고른 창에는 옅은 채움 바탕과 강조색 윤곽이 붙습니다. 전환기의 창, 그리기 자원, 아이콘은 열려 있는 동안만 있고 닫으면 모두 풀며, 닫혀 있을 때는 캐시도 타이머도 없고 창을 쓴 순서를 적은 짧은 목록만 남습니다. 관리자 권한 창이 앞에 있으면 Windows가 탐색기의 훅에 키를 주지 않아 Windows 전환기가 위 설정의 모니터에 뜹니다.

## 빌드

[README.md](README.md#build-from-source)를 보세요. 이 저장소와 PillTaskbar_BloomAddon을 나란히 받고 `bash build.sh`를 실행합니다.

## 라이선스

GNU General Public License 3.0 only(`LICENSE`). `mod/alt-tab-per-monitor.wh.cpp`는 MIT이고, 출처와 라이선스 전문은 `THIRD_PARTY.md`에 있습니다. 보증은 없습니다. 탐색기(explorer.exe) 안의 코드를 바꾸므로 본인 책임으로 쓰세요. Microsoft, Windhawk 개발자, 모드 작성자와 관계없는 프로젝트입니다.
