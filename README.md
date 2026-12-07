# OS Chat Systems

مشروع مادة Operating Systems (Fall 2026-2027). بنعمل **chat system** بطريقتين مختلفتين، وكل واحدة ليها GUI بسيط.

## النظامين
- **System A: Sockets + Multithreading** — الـ users ممكن يكونوا على نفس الـ machine أو على أجهزة مختلفة عن طريق الـ network.
- **System B: Shared Memory + Synchronization (Semaphores)** — الـ users على نفس الـ machine بس.

اللغة: C++17 على Windows.

## الفريق
| الاسم | الجزء |
|---|---|
| Ahmed | Shared Memory |
| Abdelrahman | Shared Memory |
| Alaa | Sockets |
| Basmala | Sockets |
| Radwa | GUI |

تفاصيل التقسيم جوا كل جزء بتتحدد في ملفات `docs/`.

## هيكل الـ folders

```

common/   الملفات المشتركة (constants + ChatBackend interface)
shm/      System B: Shared Memory
socket/   System A: Sockets
gui/      الـ GUI للنظامين
docs/     PROTOCOL.md + SHM_DESIGN.md + report/ + screenshots/

```

## إزاي تبني المشروع (Build)
محتاجين CMake، ولازم الفريق كله يستخدم نفس الـ compiler (MSVC أو MinGW، والفريق يتفق).

```

cmake -S . -B build
cmake --build build

```
الـ `CMakeLists.txt` لسه skeleton، وكل جزء بيتضاف لما الكود يتكتب.

## الـ Git workflow
`feature branch` ← Pull Request على `dev` ← تجربة ← دمج `dev` في `main`.

قواعد الفريق:
- كل واحد يشتغل على branch باسمه، مثلاً `feature/shm-core`، ويفتح PR على `dev`.
- ممنوع push مباشر على `main` أو `dev`.
- أسماء الـ variables والـ functions والـ comments بالإنجليزي.
- `main` مبيتحدّثش غير لما كل حاجة تتجرب على `dev` وتشتغل عند الكل.

## المواعيد
- **18/12/2026 الساعة 11:59 PM:** submit الـ zip (source code + documentation + demo video).
- **19/12 → 23/12/2026:** Face-to-Face discussion (الحضور إجباري).

## التوثيق
كل واحد بيكتب قسمه في `docs/report/` أول بأول والـ screenshots في `docs/screenshots/`، ويوم 17/12 بنجمعهم في ملف واحد للتسليم.

