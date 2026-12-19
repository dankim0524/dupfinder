# dupfinder (디스크 정리)

Linux 시스템 호출 기반 고속 중복 파일 탐지 및 디스크 용량 관리 도구입니다.

- **팀명 / 이름 / 학번:** 디스크정리 / 김건동 / 2022136010
- **개발 환경:** Ubuntu 22.04 LTS, C (GCC), POSIX IPC (`pipe`, `shm_open`, `mmap`, `sem_open`, `sigaction`)

## 폴더 구조
- `docs/`: 최종 보고서(`디스크정리_report.pdf`, `.tex`), 이미지 파일, 명세서 및 사용자 시나리오
- `slides/`: 발표 자료
- `.src/`: C 소스 코드 및 `Makefile` (`cli.c`, `comparator.c`, `dupfinder.h`, `ipc.c`, `main.c`, `report.c`, `scanner.c`, `signal.c`, `worker.c`)

## 빌드 및 실행 방법
```bash
# 컴파일
make

# 실행 예시 (-d: 대상 경로, -w: 워커 프로세스 수)
./dupfinder -d /경로/테스트폴더 -w 4
```

## 시연 동영상
- [중복처리](https://youtu.be/Tgh0yXDiW0k)
- [예외처리](https://youtu.be/4EXN58bMRjQ)
- [강제종료](https://youtu.be/9c_rFTVOl9k)
