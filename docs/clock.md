# HIDBridge의 CubeMX 클록 설정

이 문서는 STM32F407G-DISC1 보드의 [HIDBridge.ioc](../firmware/HIDBridge.ioc)에 저장한 설정을 설명한다. 아래 주파수는 CubeMX가 계산한 설계값이다. 실제 보드에서 측정한 값은 아니다.

## 1. 클록 그림부터 읽기

클록은 회로가 동작할 때 기준으로 삼는 주기적인 신호다. **1 MHz는 1초에 100만 번** 신호가 반복된다는 뜻이다. CPU와 USB 회로는 같은 보드에 있어도 필요한 주파수가 다르다. 이 프로젝트에서는 보드의 8 MHz 크리스털 하나를 이용해 두 주파수를 만든다.

```text
외부 크리스털 HSE 8 MHz
        │
        ÷ 8    (PLLM)
        │
        1 MHz
        │
        × 336  (PLLN)
        │
        336 MHz (PLL 내부 주파수, VCO)
        ├── ÷ 2 (PLLP) ── 168 MHz ── 시스템 클록 SYSCLK
        └── ÷ 7 (PLLQ) ──  48 MHz ── USB OTG FS
```

**두 갈래 모두 336 MHz에서 출발한다.** USB 클록을 계산할 때는 336을 7로 나눈다. 시스템 클록 168을 7로 나누면 24 MHz가 되어 잘못된 결과가 나온다.

## 2. CubeMX에서 같은 설정 따라 하기

기존 프로젝트를 열었다면 아래 값이 맞는지만 확인한다. 새 프로젝트에서 재현할 때도 같은 순서로 진행한다.

1. **Pinout & Configuration → System Core → RCC**에서 HSE를 `Crystal/Ceramic Resonator`로 선택한다. 보드의 외부 크리스털은 PH0과 PH1에 연결된다.
2. **Clock Configuration** 왼쪽의 HSE **Input frequency**에 `8`을 입력한다. 화면 단위는 MHz다. 설정 파일에서는 Hz 단위인 `RCC.HSE_VALUE=8000000`으로 저장된다.
3. **PLL Source Mux**에서 `HSE`를 선택한다. Mux는 여러 입력 중 하나를 고르는 스위치다. 화면에 보이는 HSI 16 MHz는 MCU 내부의 또 다른 클록이다.
4. **Main PLL**에서 아래 표의 M, N, P, Q를 맞춘다. PLL은 기준 신호를 이용해 원하는 주파수를 만드는 회로다.
5. **System Clock Mux**에서 `PLLCLK`를 선택한다. 이 선택을 해야 PLL의 168 MHz 출력이 시스템 클록으로 전달된다.
6. **AHB Prescaler**를 `/1`, **APB1 Prescaler**를 `/4`, **APB2 Prescaler**를 `/2`로 설정한다. Prescaler는 주파수를 지정한 수로 나누는 분주기다.
7. 화면 오른쪽에서 **HCLK 168**, **PCLK1 42**, **PCLK2 84**, **48MHz clocks 48**을 확인하고 저장한다.

| CubeMX 항목 | 설정 | 계산 | 결과가 쓰이는 곳 |
| --- | --- | --- | --- |
| PLLM | /8 | 8 ÷ 8 = 1 MHz | PLL의 입력 |
| PLLN | ×336 | 1 × 336 = 336 MHz | PLL 내부의 발진기(VCO) |
| PLLP | /2 | 336 ÷ 2 = 168 MHz | 시스템 클록 |
| PLLQ | /7 | 336 ÷ 7 = 48 MHz | USB Full Speed 회로 |

현재 파일에는 기본값인 PLLP가 별도 항목으로 표시되지 않는다. CubeMX 화면의 **/P**가 `/2`이고 **PLLCLK**가 168 MHz인지 보면 된다.

## 3. 주변장치마다 주파수가 다른 이유

버스는 CPU와 메모리, 주변장치가 데이터를 주고받는 통로다. STM32F407에서 APB1은 최대 42 MHz, APB2는 최대 84 MHz까지 지원한다. 그래서 168 MHz를 각각 4와 2로 나눠 공급한다.

| 화면에서 찾을 이름 | 현재 값 | 계산 | 사용 예 |
| --- | --- | --- | --- |
| SYSCLK | 168 MHz | PLLP 출력 | 시스템의 기준 |
| HCLK | 168 MHz | SYSCLK ÷ 1 | CPU, AHB 버스 |
| PCLK1 | 42 MHz | HCLK ÷ 4 | USART2 등 APB1 주변장치 |
| APB1 Timer clocks | 84 MHz | PCLK1 × 2 | TIM2, TIM3 |
| PCLK2 | 84 MHz | HCLK ÷ 2 | USART1 등 APB2 주변장치 |
| APB2 Timer clocks | 168 MHz | PCLK2 × 2 | TIM1, TIM8 |

### 예제 — TIM2로 1 ms 주기 만들기

STM32F407에서는 APB 분주값이 1이면 타이머에 해당 PCLK가 그대로 들어가고, 1보다 크면 PCLK의 두 배가 들어간다. 따라서 이 프로젝트의 TIM2 계산은 **84 MHz**에서 시작한다.

일반적인 상향 카운트 모드에서 타이머가 0부터 시작하므로 분주 레지스터(PSC)와 자동 재시작 기준값(ARR)에는 원하는 횟수보다 1 작은 값을 넣는다.

```text
PSC = 83    → 84,000,000 ÷ (83 + 1) = 1,000,000 Hz
             → 카운터가 1 µs마다 1씩 증가
ARR = 999   → 0부터 999까지 총 1,000번 카운트
             → 1 µs × 1,000 = 1 ms마다 갱신 이벤트 발생
```

이 계산은 설명용 예제다. 현재 프로젝트에 TIM2를 추가한 것은 아니다.

## 4. USB를 설정할 때 자주 헷갈리는 점

- **48 MHz와 115200 bps는 용도가 다르다.** 48 MHz는 STM32의 USB 회로가 사용하는 클록이고, 115200은 [CDC 통신 규약](protocol.md)에 정한 가상 COM 포트 설정값이다. COM 포트 속도를 바꿔도 PLLQ는 바뀌지 않는다.
- **CN1과 CN5는 확인할 대상이 다르다.** CN1의 ST-LINK가 Windows에 표시돼도 CN5의 USB 동작까지 확인된 것은 아니다. CN5에는 USB 장치 펌웨어와 데이터 케이블이 필요하다.
- **CPU 속도를 바꿀 때는 USB도 확인한다.** M이나 N을 변경하면 두 출력이 함께 바뀐다. 예를 들어 N만 336에서 320으로 바꾸면 시스템은 160 MHz가 되지만 USB는 약 45.71 MHz가 되어 48 MHz 조건을 충족하지 못한다.

## 참고 자료

- [ST UM1472 보드 사용 설명서](https://www.st.com/resource/en/user_manual/um1472-discovery-kit-for-stm32f407-mcus-stmicroelectronics.pdf#page=23) — 7.11절에서 보드의 8 MHz 크리스털과 PH0·PH1 연결을 확인할 수 있다.
- [ST RM0090 레퍼런스 매뉴얼](https://www.st.com/resource/en/reference_manual/rm0090-stm32f4xx-reference-manual-stmicroelectronics.pdf) — STM32F405/407용 RCC 장의 클록 트리와 타이머 장을 참고한다. 같은 문서에 다른 STM32F4 모델도 포함되어 있으므로 모델명을 확인한다.
