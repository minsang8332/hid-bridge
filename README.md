# HIDBridge

Windows의 가상 COM 포트 (CDC) 를 통해 USB 마우스·키보드 입력으로 변환하는 펌웨어

## 시작하기

1. STM32F407G-DISC1 보드의 **CN1**을 PC에 연결해 전원을 공급합니다.
2. **CN5**를 같은 PC에 USB 데이터 케이블로 연결합니다.

## [통신 규격](docs/protocol.md)

| 기능           | 요청 예시              | 성공 응답               |
| -------------- | ---------------------- | ----------------------- |
| 연결 확인      | `1 PING`               | `1 OK PONG`             |
| 규약 버전      | `2 VERSION`            | `2 OK VERSION 1`        |
| 펌웨어 버전    | `3 FW_VERSION`         | `3 OK FW_VERSION 1.0.0` |
| 부드러운 이동  | `4 MOVE 80 0 SMOOTH`   | `4 OK MOVE`             |
| 즉시 이동      | `5 MOVE -30 0 INSTANT` | `5 OK MOVE`             |
| 왼쪽 클릭      | `6 CLICK LEFT`         | `6 OK CLICK LEFT`       |
| 오른쪽 클릭    | `7 CLICK RIGHT`        | `7 OK CLICK RIGHT`      |
| 단일 키        | `8 KEY Q`              | `8 OK KEY Q`            |
| 조합 키        | `9 KEY ALT+1`          | `9 OK KEY ALT+1`        |
| 모든 입력 해제 | `10 RELEASE`           | `10 OK RELEASE`         |

## 테스트하기

터미널의 시리얼 연결을 닫고 `COM6`을 CN5 포트 번호로 바꾸세요. **입력을 보내면 통신 규격을 점검 할 수 있습니다.**

```powershell
.\tests\check-cdc.ps1 -Port COM6
.\tests\check-hid.ps1 -Port COM6 -KeyboardOnly
.\tests\check-hid.ps1 -Port COM6
```

<details>
<summary>CubeMX 재생성 체크리스트</summary>

- `usb_device.c` — `BridgeUsb_Class()` 등록
- `usbd_desc.c` — EF/02/01, 제품명, [버전](firmware/Core/Inc/version.h)과 연결된 `bcdDevice`
- `usbd_conf.h` — 인터페이스 3개
- `usbd_conf.c` — RX FIFO 128워드, TX FIFO 0~3 각각 64/64/16/32워드

[클록 설정](docs/clock.md) · [명령 처리](firmware/Core/Src/bridge.c) · [USB 구성](firmware/USB_DEVICE/App/bridge_usb.c)

</details>
