# CSE4070 Operating Systems — Pintos Project #2

Project #1의 User Program 최종 제출 코드(`f984020`)를 기반으로 Project #2를 개발하는 저장소입니다. 작업 브랜치는 `project2`이며, Pintos 소스는 `Project2/src`에 있습니다.

## 디렉터리 구조

```text
Repository/
├── .gitignore
├── README.md
└── Project2/
    ├── README.md
    ├── AUTHORS
    ├── LICENSE
    ├── Makefile
    └── src/
```

`AUTHORS`와 `LICENSE`는 기존 배포 정보로 유지합니다. Pintos 내부 디렉터리와 파일 이름도 유지합니다.

## 개발 상태

- Repository 구조와 문서를 Project #2 기준으로 정리했습니다.
- Alarm Clock의 Block/Wake-up, Priority Scheduling, 다중·중첩 Priority Donation, Priority Aging을 구현했습니다.
- BSD/MLFQS의 Nice, Recent CPU, Load Average와 Signed 17.14 Fixed-point Arithmetic을 구현했습니다.
- 교수자 제공 공식 Thread 테스트를 적용했습니다. 로컬 Ubuntu 22.04 WSL2 + QEMU 6.2.0에서 Thread 자동 테스트 29/29, User Program 회귀 테스트 80/80 PASS를 확인했습니다.
- 위 결과는 로컬 검증 결과이며, 학교 서버에서 검증하거나 교수자 채점을 받은 결과는 아닙니다.

Build/Test 진입점은 `Project2/src/threads`와 `Project2/src/userprog`입니다. Repository 루트에서 `Project2/src/utils`를 PATH에 추가한 뒤 각 디렉터리에서 `make`, `make check`를 실행합니다. 구체적인 명령과 수동 평가 항목은 아래 문서를 참고하세요.

상세한 개발 범위와 실행 경로는 [Project2/README.md](Project2/README.md)를 참고하세요.

## Project #1 원본

Project #1 최종 제출 소스, 설명 문서 및 보고서(`Project1/report/20211527.docx`)는 `main` 브랜치와 기준 커밋 `f984020`에 보존되어 있습니다. Project #2 작업 트리에는 별도의 Project #1 문서 보관 디렉터리를 두지 않습니다.
