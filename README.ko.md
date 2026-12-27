# <img src="docs/icon.png" width="44" height="44" align="absmiddle" alt=""> R WorldSDR

[English](README.md) | **한국어**

전 세계 공개 WebSDR 수신기(OpenWebRX, KiwiSDR)가 지금 받고 있는 FM, AM, 단파
방송을 듣는 앱입니다. 방송국을 고르면 앱이 그 수신기를 알아서 맞춥니다. 계정이나
플러그인은 필요 없습니다.

- 42개국의 수신기 202곳: FM 1,628, AM 1,119, 단파 1,842개 항목
- 라디오 표시창: 7세그먼트 주파수, RDS 이름과 텍스트, 신호 세기와 L/R 미터
- 수신기 대역의 실시간 워터폴과 방송국 라벨. 라벨을 누르면 그 방송국으로 바뀝니다.
- 방송국, 장르, 지역, 주파수로 검색. 지역을 누르면 그 수신기의 방송만 보입니다.
- 단파는 지금 방송 중인 항목만 보입니다(EiBi 편성표, UTC 기준).
- RDS 이름이 없는 FM 신호도 "*도시* *주파수*MHz"로 나와, 들리는 방송은 모두 목록에 있습니다.

![웹](docs/screenshots/web.png)

## 설치

모든 파일은 [Releases 페이지](https://github.com/rainygirl/rworldsdr/releases/latest)에 있습니다.

### 웹 (데스크톱 브라우저)

웹 앱은 방송국 데이터까지 들어 있는 HTML 파일 하나입니다.

1. [`rworldsdr.html`](https://github.com/rainygirl/rworldsdr/releases/latest/download/rworldsdr.html)을 내려받습니다.
2. Chrome, Safari, Firefox, Edge 중 하나로 엽니다(더블클릭하거나 브라우저 창에 끌어다 놓기).

서버도 설치도 필요 없습니다. 로컬 파일로 열거나 `http://`로 제공하세요.
`https://` 페이지에서는 브라우저가 대부분의 수신기가 쓰는 `ws://` 연결을 막습니다.

### macOS

![macOS](docs/screenshots/macos.png)

같은 페이지를 네이티브 창(WKWebView, 제목 표시줄 없음)으로 띄우는 앱입니다.
Apple Silicon Mac, macOS 13 이상이 필요합니다.

앱을 종료하고 터미널에서 아래 명령을 실행하면 설치 또는 업데이트됩니다. 처음 설치할 때는 `~/Applications`에 저장됩니다.

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/rworldsdr/main/app/update.sh | /bin/bash
```

1. [`R-WorldSDR-macOS.zip`](https://github.com/rainygirl/rworldsdr/releases/download/mac-1.2.3/R-WorldSDR-macOS.zip)을
   내려받아 압축을 풉니다.
2. **R WorldSDR.app**을 응용 프로그램 폴더로 옮깁니다.
3. 이 앱은 ad hoc 서명이라 공증(notarization)을 받지 않았습니다. 그래서 처음에는 macOS가
   열기를 거부합니다. 앱을 오른쪽 클릭해 **열기**를 고르거나 다음 명령을 실행하세요.

   ```sh
   xattr -dr com.apple.quarantine "/Applications/R WorldSDR.app"
   ```

직접 빌드하려면 Xcode 명령줄 도구로:
`git clone https://github.com/rainygirl/rworldsdr && cd rworldsdr && sh app/build.sh`

### Windows

![Windows](docs/screenshots/windows.png)

같은 페이지를 WinUI 3 창으로 띄우는 앱으로, 모양은 Mac 앱과 같습니다. 제목 표시줄이
없고, 표시창 위의 띠나 표시창을 잡아 창을 옮기며, 더블클릭하면 최대화됩니다.
Windows 10(1809) 이상, x64 또는 ARM64가 필요하고, Windows에 들어 있는 Edge WebView2
런타임을 씁니다.

1. [`R-WorldSDR-Windows-x64.zip`](https://github.com/rainygirl/rworldsdr/releases/latest/download/R-WorldSDR-Windows-x64.zip)을
   내려받아(ARM PC는 [`R-WorldSDR-Windows-arm64.zip`](https://github.com/rainygirl/rworldsdr/releases/latest/download/R-WorldSDR-Windows-arm64.zip))
   원하는 곳에 압축을 풉니다.
2. `R WorldSDR` 폴더의 **RWorldSDR.exe**를 실행합니다. .NET과 Windows App SDK가
   들어 있어 따로 설치할 것이 없습니다.
3. 코드 서명을 하지 않아 처음 실행할 때 SmartScreen이 "Windows의 PC 보호"를 띄울 수
   있습니다. **추가 정보**를 누르고 **실행**을 고르세요.

직접 빌드하려면 Windows에서 .NET 10 SDK로
`dotnet publish win/RWorldSDR.csproj -c Release -r win-x64 -p:Platform=x64`
(`.github/workflows/windows.yml`이 두 아키텍처를 이렇게 빌드합니다).

### RenkuOS / Haiku

![RenkuOS](docs/screenshots/renkuos.png)

표시창, 워터폴, 방송국 목록을 그대로 옮긴 Be API 네이티브 앱입니다. x86_64, arm64,
32비트 x86(x86_gcc2 하이브리드)을 지원합니다. 1.2.0부터 시스템의 UI 배율(150%, 200%)을
따르고, 레티나 화면에서는 두 배 크기로 선명하게 그려집니다.

**패키지 저장소에서 설치** (권장: `pkgman update`로 계속 최신으로 유지됩니다)

```sh
pkgman add-repo https://pkgman.rainygirl.com/$(getarch)   # 처음 한 번
pkgman install rworldsdr                                  # 32비트 x86은 rworldsdr_x86
```

**GitHub에서 설치**: Releases 페이지에서 내 시스템에 맞는 패키지를 내려받아
`~/config/packages`에 넣으면 바로 활성화됩니다. 이 패키지는 OpenSSL이 필요합니다.
저장소에서 설치하면 자동으로 함께 설치되지만, 파일로 설치할 때는 없으면 먼저 설치하세요
(`pkgman install openssl3`, 32비트 x86은 `openssl3_x86`).

| 시스템 (`getarch`) | 패키지 |
| --- | --- |
| x86_64 | `rworldsdr-1.0.0-1-x86_64.hpkg` |
| arm64 | `rworldsdr-1.0.0-1-arm64.hpkg` |
| x86_gcc2 (32비트) | `rworldsdr_x86-1.0.0-1-x86_gcc2.hpkg` |

```sh
cp rworldsdr-1.0.0-1-x86_64.hpkg ~/config/packages/
```

Deskbar의 **Applications > R WorldSDR**에서 실행합니다. R AppMarket에서도 설치할 수
있습니다. 소스에서 빌드하는 방법은 [renkuos/README.md](renkuos/README.md)를 보세요.

## 폴더 구성

| 경로 | 내용 |
| --- | --- |
| `index.html` | 빌드된 웹 앱(템플릿과 데이터가 한 파일에. 릴리스 파일명은 `rworldsdr.html`) |
| `src/template.html` | 페이지 소스. 방송국 데이터는 `src/data/receivers.json` |
| `src/tools/` | 수신기 스캔, 데이터 빌드(`gen_new.py`, `add_unnamed.py`, `fmpeaks.py`), 수신기 점검(`check_receivers.py`) |
| `app/` | macOS 앱(`main.swift`, `build.sh`, 아이콘) |
| `win/` | Windows 앱(WinUI 3, C#) |
| `renkuos/` | RenkuOS / Haiku 앱(C++, Be API) |

스캔 원본과 내려받은 원자료(`src/data/scan`, `src/data/dl`)는 저장소에 넣지 않았습니다.
스캔 도구로 다시 만들 수 있습니다.

템플릿이나 데이터를 바꾼 뒤에는 `index.html`을 다시 빌드합니다:
`cd src/tools && python3 -c "import common; common.build()"`. 이어서 Mac 앱은
`sh app/build.sh`로, RenkuOS 앱 데이터는 `sh renkuos/tools/export-data.sh`로
갱신합니다. 그다음 `node src/tools/fitcheck.js`로 OpenWebRX 방송국이 모두 자기를
담는 대역 프로필 안에 있는지 확인합니다. 프로필 가장자리에서 FM은 90 kHz, AM과
단파는 5 kHz 안쪽이어야 합니다(웹 페이지, RenkuOS 앱, `check_receivers.py`가 같은
규칙을 씁니다).

수신기는 대역 프로필을 바꾸기도 하고 사라지기도 합니다. `python3 src/tools/check_receivers.py`는
수신기마다 잠깐씩(대역 전환 없이) 접속해, 프로필 id가 바뀐 곳, 대역이 없어진 곳,
응답하지 않는 곳을 알려 줍니다. `--fix`를 붙이면 id를 고치고 더는 어느 프로필에도
들지 않는 방송국을 뺍니다. 계속 응답하지 않는 수신기를 지우는 일은 손으로 합니다.

## 수신기 이용 예절

수신기는 모두 자원봉사자가 운영하고, 동시 접속 자리가 몇 개뿐입니다. 한 수신기를
몇 시간씩 붙잡거나 여러 개를 한꺼번에 열지 마세요. 익명 사용자를 제한하거나 막는
수신기는 그 뜻을 존중해 주세요. 스캔 도구는 대역 전환 사이에 25초 이상 기다리고,
수신기마다 연결을 하나만 씁니다.

## 라이선스

MIT. [LICENSE](LICENSE)를 보세요. RenkuOS 앱에는 웹 페이지와 같은 폰트 Doto와
Geist(SIL Open Font License 1.1, `renkuos/fonts/`)와 퍼블릭 도메인인
[region-flags](https://github.com/googlefonts/noto-emoji/tree/main/third_party/region-flags) 국기 이미지가 들어 있습니다.
Windows 앱은 [Twemoji Country Flags](https://github.com/talkjs/country-flag-emoji-polyfill) 폰트로 국기를
보여 줍니다(MIT, Twemoji 그림은 CC-BY 4.0, `win/TwemojiCountryFlags-LICENSE.md`).
