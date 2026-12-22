# CSE4070 Operating Systems — Pintos

| 프로젝트 | 주요 구현 | 소스 |
| --- | --- | --- |
| [Project 1 · User Programs](Project1/README.md) | 인자 전달, 시스템 콜, 프로세스 동기화 | [Project1/src](Project1/src) |
| [Project 2 · Threads](Project2/README.md) | Alarm Clock, 우선순위 스케줄링, Priority Donation, MLFQS | [Project2/src](Project2/src) |
| [Project 3 · Virtual Memory](Project3/README.md) | 지연 적재, 스택 확장, 페이지 교체, 스왑, 메모리 매핑 | [Project3/src](Project3/src) |
| [Project 4 · File System](Project4/README.md) | 파일 확장, 하위 디렉터리, 버퍼 캐시 및 동기화 | [Project4/src](Project4/src) |

각 프로젝트는 해당 시점의 Pintos 소스를 독립적으로 포함한다. Project 3과 Project 4는 각 제출 시점의 소스이므로 파일 시스템 통합 전후의 가상 메모리 코드를 각각 확인할 수 있다.

## Project 2 개발 기록

- Repository 구조와 문서를 Project #2 기준으로 정리했습니다.
- Alarm Clock의 Block/Wake-up, Priority Scheduling, 다중·중첩 Priority Donation, Priority Aging을 구현했습니다.
- BSD/MLFQS의 Nice, Recent CPU, Load Average와 Signed 17.14 Fixed-point Arithmetic을 구현했습니다.
- Thread 테스트를 적용했습니다. 로컬 Ubuntu 22.04 WSL2 + QEMU 6.2.0에서 Thread 자동 테스트 29/29를 확인했습니다.

Build/Test 진입점은 `Project2/src/threads`와 `Project2/src/userprog`입니다. Repository 루트에서 `Project2/src/utils`를 PATH에 추가한 뒤 각 디렉터리에서 `make`, `make check`를 실행합니다. 구체적인 명령과 수동 평가 항목은 아래 문서를 참고하세요.

상세한 개발 범위와 실행 경로는 [Project2/README.md](Project2/README.md)를 참고하세요.
