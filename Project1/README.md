# Pintos Project 1 - User Program

## 프로젝트 개요

교육용 운영체제 Pintos에서 사용자 프로그램 실행을 지원하기 위한 User Program 기능을 구현했습니다.

## 주요 구현 내용

### Argument Passing
- command line을 argument 단위로 분리
- user stack에 argument 문자열과 pointer 배치
- stack alignment 처리
- argc, argv, fake return address 구성

### User Memory Access
- system call을 통해 전달되는 user address 검증
- NULL pointer, unmapped address, kernel address 접근 방지
- `is_user_vaddr()`와 `pagedir_get_page()`를 이용한 address validation

### File Descriptor
- process별 file descriptor table 구현
- stdin(0), stdout(1), 일반 file descriptor 관리
- process 종료 시 열린 file 정리

### System Calls
다음 system call을 구현했습니다.

- halt
- exit
- exec
- wait
- create
- remove
- open
- filesize
- read
- write
- seek
- tell
- close

### Process Synchronization
부모와 자식 process 사이에서 공유해야 하는 정보를 `child_info` 구조체로 관리했습니다.

- `load_sema`: 자식의 executable load 완료 동기화
- `wait_sema`: 자식 process 종료 동기화

### Filesystem Synchronization
filesystem 관련 system call의 공유 자원 접근을 lock으로 보호했습니다.

실행 중인 executable에 대해서는 write를 제한하고 process 종료 시 제한을 해제하도록 구현했습니다.

### Additional System Calls
다음 두 system call을 추가했습니다.

- `fibonacci(int n)`
- `max_of_four_int(int a, int b, int c, int d)`

4개의 argument를 전달하기 위한 `syscall4` interface도 추가했습니다.

## 테스트 결과

전체 Pintos Project 1 테스트:

    All 80 tests passed.

Additional System Call:

    additional 10 20 62 40
    55 62
    additional: exit(0)

## 주요 문제 해결

`exec()`와 `wait()` 구현 과정에서 자식 process가 먼저 종료된 후 부모가 자식 thread 정보를 참조할 수 있는 문제가 있었습니다.

부모와 자식이 공유해야 하는 상태를 thread 자체와 분리하여 `child_info` 구조체에서 관리하고, semaphore를 이용해 load 완료와 process 종료 시점을 동기화하도록 변경했습니다.

또한 system call에서 잘못된 user pointer가 kernel에 전달될 수 있으므로 공통 address validation 로직을 구성하여 잘못된 memory access가 kernel 동작에 영향을 주지 않도록 처리했습니다.

## 배운 점

- User mode와 Kernel mode 사이의 System Call 동작 과정
- Virtual Memory 기반 User Address 검증
- Process 생성과 종료 과정의 생명주기 관리
- File Descriptor를 통한 파일 추상화
- Lock과 Semaphore를 이용한 동기화
- 공유 상태와 객체의 생명주기를 고려한 자료구조 설계
