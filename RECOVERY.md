# T70 Pro 터치 드라이버 복구

## 준비

이 저장소의 [t70pro 브랜치](https://github.com/t70-pro-multi-os/t70pro-himax-touch/tree/t70pro)를 빌더의
`~/src/t70pro-himax-touch`에 한 벌만 둔다. [XNU 커널](https://github.com/t70-pro-multi-os/xnu-mtk)은
`~/src/xnu-mtk`에서 따로 관리한다. 이 드라이버는 커널 빌드에 자동으로 포함되지 않는다.

빌더의 기존 [Mu-Silicium](https://github.com/t70-pro-multi-os/Mu-Silicium/tree/600daa304e21d0b1b79e676299b7baa23a85436c)에서
HimaxCore와 MtkI2cCore 소스·헤더 네 개를 읽는다. 기본 경로는
`~/teclast-t70pro/Mu-Silicium`이다. 다른 환경에서는 `MU_SILICIUM`을 설정한다.
빌드 스크립트는 네 파일의 SHA-256을 검사한다. 파일이 달라졌다면 동작 변경을 검토한 후 다시 시험한다.

Mac에서 Xcode 27.2의 macOS SDK와 DriverKit SDK로 컴파일한다. 처음 빌드할 때
공개 [Apple IOHIDFamily](https://github.com/apple-oss-distributions/IOHIDFamily/tree/777ccd9698845aadf711e32d843c8c9b777431d9)의
의존 헤더 세 개를 출력 폴더에 받고 고정 해시를 확인한다. 원본 SDK, 펌웨어와 바이너리는 저장소에 넣지 않는다.

## 순정 기기 트리 확인

빌더에 Python 3과 device-tree-compiler가 필요하다. [기기 트리 복구 절차](https://github.com/t70-pro-multi-os/Mu-Silicium/blob/t70pro/Platforms/Teclast/t70proPkg/Xnu/RECOVERY.md)로
준비한 G3D1 순정 DTB를 사용한다. 인자를 생략하면 `~/out/t70pro-xnu/stock-fdt/effective.dtb`를 검사한다.

```sh
cd ~/src/t70pro-himax-touch
python3 -B scripts/check-board.py
```

## macOS 호스트 빌드와 입력 검사

Mac에서 OrbStack으로 연결된 같은 작업 폴더를 사용한다.

```sh
cd ~/OrbStack/builder/home/builder/src/t70pro-himax-touch
bash scripts/build-mac.sh
```

Mac에서 다른 경로를 쓰는 경우 `BUILDER_HOME`은 빌더 홈의 마운트 경로로 지정한다.
출력은 빌더의 `~/out/t70pro-himax-touch` 아래에 모인다.
`libT70HimaxHID.a`는 일반 arm64 커널 아카이브이고 `T70EventService.dext`는 arm64e용 개발 빌드다.
호스트 재생 시험은 실제 SDK 구조체와 모의 I²C 레지스터를 사용한다.
모의 입력의 좌표, 접점 번호, 손가락을 뗄 때의 마지막 위치와 전달 실패 후 재시도를 확인한다.

## 실기기 작업 경계

현재 단계에는 드라이버 설치, 기기 부팅, 화면 입력이나 실물 버스 전송이 포함되지 않는다.
실기기 통합에는 MT6789 보드 공급자의 GPIO9 인터럽트, I²C와 DMA 자원 소유권,
실제 프레임버퍼 UUID와 IOHIDFamily ABI 확인이 필요하다. 펜 데이터가 들어간 패킷은 전체
체크섬을 검증하고 손가락만 전달한다. 패널 펌웨어 쓰기와 GPIO152 리셋은 수행하지 않는다.
