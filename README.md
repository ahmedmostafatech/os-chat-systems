# OS Chat Systems

مشروع مادة Operating Systems (Fall 2026-2027). بنعمل **chat system** بطريقتين مختلفتين، وكل واحدة ليها GUI بسيط.

## النظامين
- **System A: Sockets + Multithreading** — الـ users ممكن يكونوا على نفس الـ machine أو على أجهزة مختلفة عن طريق الـ network.
- **System B: Shared Memory + Synchronization (Semaphores)** — الـ users على نفس الـ machine بس.

اللغة: C++17 على Windows.

الـ GUI بيستخدم **Dear ImGui (Win32 + DirectX 11)** — مكتبة خفيفة (~5 MB) مضمّنة مباشرة في `gui/third_party/imgui/`، ومش محتاجة تسطيب SDK تقيل بحجم 3 GB.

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

## تجهيز البيئة وتشغيل C++ على VS Code (Setup & Build)
الفريق كله موحّد على **Windows + VS Code + MinGW (GCC) + CMake + Dear ImGui** (مساحة خفيفة ~150 ميجا فقط، بدون الحاجة لتسطيب Qt):

1. **تسطيب الـ Compiler و CMake (خطوة واحدة في الـ Terminal):**
   - افتح PowerShell أو CMD ونفّذ الأمر ده (بينزل `g++` و `CMake` و `Ninja` ويضيفهم للـ PATH تلقائياً):
     ```powershell
     winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT
     ```
   - اقفل الـ Terminal وافتحه تاني، واتأكد إنهم شغالين بأمر: `g++ --version` و `cmake --version`.

2. **تجهيز VS Code:**
   - افتح فولدر المشروع في **VS Code**.
   - نزّل إضافتين من تبويب Extensions (من Microsoft):
     1. **C/C++**
     2. **CMake Tools**
   - اضغط `Ctrl+Shift+P` واكتب `CMake: Select a Kit` واختار **GCC (MinGW)**.

3. **أوامر البناء (Build):**
   ```bash
   cmake -S . -B build -G Ninja
   cmake --build build
   ```

(ملاحظة: الـ CMakeLists.txt لسه skeleton، وكل جزء بيتضاف لما الكود يتكتب).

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

