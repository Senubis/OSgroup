# Lab5 模块一、二 AI 辅助学习与实验记录

负责人：2411356-华轩宁  
实验内容：用户态系统调用、创建并加载第一个用户进程  
工程目录：`E:\os-labs\lab5\lab5`


## 用户提问 1

我正在做 uCore Lab5 的功能模块一和模块二，想先弄明白两个模块是怎么接起来的。现阶段先作为学习辅导，不用给我完整代码或提示词。

我的理解是，Lab4 已经能启动内核线程了，Lab5 要让程序第一次跑到用户态。那用户程序要打印一个字符时，为什么还得用 `ecall` 回到内核？`ecall` 是不是就相当于调用一个内核函数？

## AI 回答 1

可以先拿 `hello` 打印字符这件事来走一遍。用户程序里的 `cprintf()` 可以在用户态完成字符串格式化，真正把字符送到控制台时，它通过 `SYS_putc` 请内核代为处理。

普通的 C 函数调用跳到另一个函数后，CPU 仍然在原来的特权级运行。`ecall` 会触发一次异常。对本实验中的用户调用，CPU 从 U 态（用户态）切到 S 态（内核态），按内核设置的异常入口开始执行。内核再根据调用号决定是不是要打印字符。

```text
用户态 hello → cprintf → sys_putc → ecall
                                      ↓
                         内核保存现场、查表、输出字符
                                      ↓
                     sret → 用户态从 ecall 的下一条继续
```

模块一负责这段往返。模块二负责让 `hello` 一开始有代码、有栈、有入口，能先在用户态运行起来。读代码时可以先问两个问题：**这次回到用户态要恢复哪些值？第一次没有现成的用户现场，这些值由谁填？**

## 用户提问 2

我想从调用链开始看代码。准备先看用户库怎么把参数送进寄存器，再看异常入口怎么保存，最后看返回。CPU 进入内核后，用户寄存器会由 CPU 全部保存下来吗？我该从哪些文件找？

## AI 回答 2

这个阅读顺序可以直接跟着 `getpid()` 走。它没有业务参数，方便你先看清调用号和返回值怎样经过同一个寄存器。

1. **看参数怎么送进去。** 从工程里的 `user/libs/syscall.c` 和 `libs/unistd.h` 开始。调用号放在 `a0`，参数依次放在 `a1` 至 `a5`。例如 `getpid()` 只需要放调用号。
2. **看谁保存了寄存器。** 读 `kern/trap/trapentry.S`。CPU 会在异常时记录返回地址、异常原因以及原特权级等状态。保存通用寄存器是 `SAVE_ALL` 的工作，它把这些值和 `sstatus`、`sepc` 等放在内核栈上的 `trapframe` 里。可以把 `trapframe` 理解为这次异常的寄存器记录。
3. **看内核怎么找到对应服务。** 读 `kern/trap/trap.c` 的 `trap()` 与 `exception_handler()`，再看 `kern/syscall/syscall.c` 的 `syscall()`。进入异常处理时，`trap()` 让 `current->tf` 指向本次现场，分发函数就从这里取参数和写回结果。
4. **回到汇编看返回。** `__trapret` 用 `RESTORE_ALL` 恢复现场，然后执行 `sret`。返回 U 态时，`sscratch` 留下内核栈顶，下次用户程序触发异常时可以换到这张栈。返回 S 态时，`sscratch` 清零，下一次内核异常继续用当前内核栈。

读完后可以试着回答：进内核前 `a0` 是 `SYS_getpid`，为什么出去时同一个寄存器会变成实际 PID？线索在分发函数写回的位置，以及恢复宏从哪里重新加载 `a0`。

## 用户提问 3

噢噢噢噢然后我大概了一下，`a0` 先被保存到异常现场，`syscall()` 再覆盖现场里的 `a0`，最后汇编把新值装回寄存器。为什么 `epc` 要加 4？如果分发表里的编号在范围内，可是对应那一项没有函数，是不是也算无效？

## AI 回答 3

对，查表需要过两关：调用号在数组索引范围内，并且对应表项有函数。Lab5 的表里有空位，两种情况都返回 `-E_INVAL`。比较时使用完整的 64 位调用号。如果把它先截成低 32 位，一个高位非零的非法编号就可能变成合法编号。

`epc` 是现场里保存的指令地址。对用户 `ecall`，这个地址指向刚执行的 `ecall`，而它的长度固定是 4 字节。因此 `exception_handler()` 识别到 `CAUSE_USER_ECALL` 后先加 4，再做系统调用。若仍用原地址返回，同一条 `ecall` 就会再次触发异常。

这个规则要跟着异常种类用。比如实验里的 S 态断点可能由 2 字节的 `c.ebreak` 或 4 字节的 `ebreak` 触发，需要结合指令编码判断。访问坏地址造成缺页时，则要按缺页处理逻辑决定能否继续，统一把地址加 4 会掩盖原来的问题。

可以把模块一的要求写成三个检查：**合法编号查对函数，非法编号返回错误，正常返回时下一条指令只开始执行一次。** 课程内置检查用 `0x1000 → 0x1004` 和 `getpid` 的结果分别验证了地址与返回值。

## 用户提问 4

那模块二里，第一个用户程序还没执行过 `ecall`，应该没有可供恢复的用户现场。是 `user_main()` 先作为内核线程运行，装好 ELF 之后自己再构造一份现场吗。只调用 `do_execve()` 是不是还不够？函数返回时怎么才能进用户态？

## AI 回答 4

你的理解对。先在 `kern/process/proc.c` 跟着两层线程创建看。启动时，`proc_init()` 建立 PID 为 0 的 `idleproc`，再创建 PID 为 1 的 `initproc`。后者运行 `init_main()`，由它创建运行 `user_main()` 的内核线程。`user_main()` 按编译时的选择找出嵌入内核镜像里的 ELF，默认选 `exit`，评分时使用 `TEST` 等宏指定的程序。

第一次切换的关键在 `kernel_execve()`。它让 `current->tf` 指向当前线程内核栈顶部的现场。装载器在里面填好用户栈指针和 ELF 入口，把 `sstatus.SPP` 清零，使 `sret` 的目标特权级为 U 态。成功后，`kernel_execve()` 把这份现场交给 `forkrets`，通过 `__trapret` 恢复寄存器，最后执行 `sret`。如果装载完只按普通 C 调用返回，CPU 仍在 S 态执行后面的内核代码。

普通用户程序调用 `exec` 时，已经通过 `ecall` 进入内核，有一份可修改的现场。成功后替换现场中的入口、栈和相关状态，原系统调用返回路径就能把它送到新程序。两个入口的区别可以用一句话记：**首次启动拿内核栈顶的现场进入返回汇编，用户 exec 借正在处理的这次异常返回。**

## 用户提问 5

我想先把 ELF 装载的要求理出来。假设一个段在文件里只有 1000 字节，但运行时需要 5000 字节，应该只复制那 1000 字节，剩下的清零。我还不清楚段从页中间开始时怎么复制，以及为什么用户栈和代码不能直接用一样的权限。

## AI 回答 5

先分清 ELF 段描述的两个长度。`p_filesz` 是文件中有多少字节，`p_memsz` 是这个段在内存中总共占多少字节。你的例子里，从段的起始地址算，前 1000 字节来自文件，接下来的 4000 字节应为零。

在这份实现中，内核按页分配空间。每页先清零，再求“当前页”和“该段有文件内容的虚拟地址范围”的交集。假设段从一页内偏移 32 字节的位置开始，就从这页的第 32 字节开始写入，而下一页按自己的交集重新计算。这样页里文件内容之前和之后的空白都保持为零。BSS 指的是只在运行时占内存的零初值数据，`testbss` 就会检查这部分。

权限来自 ELF 段属性和该区域的用途。一般代码页需要读和执行，用户栈需要读和写。让栈也能执行会额外开放权限。本实验的栈最低一页没有映射，用作保护页。页表只映射用户地址还不够，最后需要确认 ELF 入口属于可执行段，才能把它交给 CPU 执行。

对应到 `load_icode()`，可以按这个顺序检查：**文件范围有据可读 → 虚拟地址范围合规 → 分配页并复制 → 用权限限制访问 → 首次运行的栈和入口有效。**

## 用户提问 6

用户自己调用 `exec` 时，新 ELF 的指针还指在它原来的地址空间里。如果先释放旧页表，再用原指针加载，是不是就读不到了？加载到一半失败时，能不能返回原程序继续执行？

## AI 回答 6

确实会遇到这个问题。释放旧地址空间之后，原来的用户指针就失去了原本的地址翻译。本工程的 `do_execve()` 会先检查名称和镜像缓冲区，读取程序名，并把用户提供的镜像暂存到内核页。接着切换到启动页表，减少旧地址空间的引用计数。计数归零才回收旧空间，随后用内核里的副本加载新 ELF。

能否回到原程序取决于失败的位置。

- **旧空间仍保留。** 例如镜像地址非法，或者暂存镜像时申请内存失败。这时可以把错误返回给用户程序，原程序的代码和栈仍可用。
- **已经交出旧空间。** 接下来若发现 ELF 段重叠、范围越界或分配失败，就回收新地址空间已经取得的资源，并通过 `do_exit()` 结束进程。旧程序的代码与栈已不属于当前进程，无法从原现场继续。

内核第一次发起 `exec` 时，原先没有用户空间可替换，装载失败就把错误交回调用方。隔离测试从内核直接调用 `do_execve()` 检查了装载器的清理过程：镜像前面的段成功分配页面，后面的段检查失败。函数返回错误后，空闲物理页数恢复。

## 用户提问 7

我把 `do_wait()` 的逻辑整理了一下，传正 PID 就等指定子进程，传 0 就等任意一个直属子进程。如果子进程还在跑，就把自己睡眠，醒了以后后重新找？如果已经退出，就先写退出码，再删掉那个进程。这样是不是就能保证重复等同一个 PID 不会再回收一次？那为什么子进程退出时不直接把自己的内核栈也释放掉？

## AI 回答 7

这几个步骤顺序对。还要加两个检查。第一，指定 PID 时，即使哈希表里找到了进程，也要确认它的 `parent` 是当前进程。第二，如果传了退出码指针，要给整个 `int` 预留可写空间。发现这个地址不可写时，返回 `-E_INVAL`，把仍可等待的子进程留给下一次合法调用。

子进程调用退出接口时，CPU 还在它自己的内核栈上执行。此时把那张栈还给分配器，会让正在执行的代码失去所用的栈。退出方先交出用户地址空间、记录退出码，留下 `PROC_ZOMBIE` 状态，等待父进程把它从进程表摘掉。父进程这时用的是自己的内核栈，可以释放子进程的栈和控制块。摘除之后，即使再次传入同一个 PID，也找不到已回收的那个子进程。

还有一个需要防住的时序。假如父进程刚检查到子进程还活着，子进程就退出了，而父进程随后才把自己标成睡眠，就可能错过唤醒。这份单核实验把**检查子进程、设置 `WT_CHILD` 和睡眠状态、进入调度**接在关本地中断的过程中。退出方检查父进程是否在等，父进程醒来后再次确认有哪个子进程已退出。这样即使等的是任意子进程，醒来时也会按实际状态决定回收谁。


## 用户提问 8

我读到 `trap()` 里有两份指针，一份是传进来的 `tf`，一份是从 `current->tf` 里拿出来的 `otf`。既然这次处理的就是 `tf`，能不能处理完以后直接让 `current->tf` 指着它？另外，这里为什么在分发前就判断 `in_kernel`？

## AI 回答 8

可以把 `current->tf` 看作进程暂时对外使用的“当前异常现场”。外层还在处理时，内核可能因另一条指令或另一次中断进入异常处理。如果内层直接把指针换成自己的现场，以后又不恢复，外层继续调用 `syscall()` 等读取现场的代码时，就可能拿错记录。

所以 `kern/trap/trap.c` 里的 `trap()` 先保存原指针 `otf`，暂时让 `current->tf = tf`，处理完再恢复。**恢复的是进程结构体里的指针。** 本次现场仍在栈上，`syscall()` 已经写入的返回值和新的 `epc` 也仍在里面。汇编的 `__trapret` 最后用栈上的这份现场恢复 CPU。

`in_kernel` 要在分发前从 `SPP` 读出来，因为处理过程可能修改现场。比如用户 `exec` 会重填入口、栈和返回状态。函数末尾的退出标记与重新调度检查，关心的是**这次异常是否原本来自用户态**。至于 `sret` 最终返回哪个特权级，则读修改完成后的 `SPP`。两处判断用的是同一个字段在不同时间点的值。

## 用户提问 9

我发现 `struct context` 保存了一份寄存器，`trapframe` 又保存了一份。新线程还会经过 `forkret` 和 `forkrets`，这两个名字也很像。我想试着按实际执行顺序把它们区分开，应该从哪里看？

## AI 回答 9

先看 `kern/process/switch.S` 的 `switch_to()`。它在调度时保存和恢复内核函数调用所需的上下文，包括 `ra`、`sp` 和 `s0–s11`。调度器切回一个已经运行过的进程时，这组寄存器让它接着执行先前暂停的内核路径。

`trapframe` 保存的是异常返回所需的现场，比 `context` 多了通用寄存器和 `sstatus`、`sepc` 等异常状态。之所以需要两份记录，可以想一个具体过程：用户进程执行 `ecall` 后，先在内核栈上保存用户寄存器。它在系统调用中需要等子进程，于是进入调度器。切回它时，`context` 让它先接着做 `wait`。等 `wait` 做完，再用 `trapframe` 回到用户程序。

首次调度时的接口约定如下。

```text
switch_to → 用 context 恢复内核栈和返回地址
          → forkret（C 函数，取 current->tf）
          → forkrets（汇编，把 sp 移到这份 trapframe）
          → __trapret → sret
```

`kernel_thread()` 已把内核线程的首次入口设为 `kernel_thread_entry`，把线程函数和参数放在 `s0`、`s1`。在 `kern/process/entry.S` 里可以看到，入口把 `s1` 移到 `a0`，再用 `jalr s0` 调线程函数。首个用户程序装载成功时，`kernel_execve()` 已经在目标线程里，因此可以直接把栈顶现场交给 `forkrets`。正式工程中，新线程的 `context` 如何安排到 `forkret` 仍由待联调的 `do_fork()` 接口负责。

## 用户提问 10

`user_main()` 里我没看到打开文件，只看到 `KERNEL_EXECVE(exit)` 和 `KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE)`。如果我运行 `make build-hello`，从编译好的 `hello` 到内核能找到它，中间到底是怎么接上的？

## AI 回答 10

可以沿 Makefile 找三个位置。第一处是用户程序的链接规则。它用 `tools/user.ld` 把用户代码和用户库链接成 ELF，例如 `obj/__user_hello.out`。这份 ELF 自带入口地址、各段的地址和大小。第二处是内核链接规则，`--format=binary` 把用户 ELF 的整个字节内容作为数据嵌入内核镜像。链接器也生成对应符号，例如 `_binary_obj___user_hello_out_start` 和 `_binary_obj___user_hello_out_size`。

第三处是 `build-%` 规则。`make build-hello` 会把 `TEST` 设为 `hello`，另外两个宏分别指向镜像起始符号和大小符号。于是 `KERNEL_EXECVE2` 可以把名称、起始地址和大小交给 `kernel_execve()`。其中 `_out_size` 是链接器提供的绝对符号值，表示长度。代码把该符号值转成 `size_t` 使用，读取镜像字节时用的是 `_out_start`。

普通构建没有指定 `TEST` 时，`user_main()` 走 `KERNEL_EXECVE(exit)`。所以可以分别看两个东西：**构建阶段把哪些 ELF 嵌进镜像，运行阶段从这些 ELF 中挑哪一个。** 在隔离 QEMU 中，运行 `build-hello` 生成的镜像时打出了 `name = "hello"`，运行普通构建生成的镜像时打出了 `name = "exit"`。

## 用户提问 11

`setup_pgdir()` 给新进程分配了一页根页表，然后用 `memcpy` 从启动页表整页复制。我以为每个用户进程应该有自己的地址空间。起步就复制内核页表，会不会让所有用户进程能访问同一片内核内存？为什么不从空页表开始？

## AI 回答 11

分别看**地址有没有映射**和**当前特权级能不能访问这个地址**。新根页表复制启动页表，是为了保留内核需要的映射。换好 `satp` 后，CPU 还在执行内核指令，接着还要通过内核栈和异常返回路径进入用户态。如果刚切换的页表里缺失这些映射，CPU 会在完成切换前就取不到指令或访问不到栈。

权限由实际页表项约束。这些内核映射没有 `PTE_U` 用户访问位，用户程序无法用 U 态读写它们。新进程拥有单独分配的根页表，`load_icode()` 再加入自己的用户段和用户栈。这样，两个进程即使使用相同的用户虚拟地址，也能在各自的页表下找到自己的物理页。

隔离运行 `pgdir` 时，输出中的用户代码为 `ur-x`，用户栈为 `urw-`，内核映射显示为 `-rwx`。其中开头的 `u` 表示用户可访问。这个输出可以和 `kern/mm/pmm.c` 的 `print_pgdir()` 对照着读。

## 用户提问 12

我原本想，`waitpid(pid, &code)` 只写一个 `int`，检查 `&code` 落在用户地址范围内应该就够了。后来看到 `user_mem_check()` 既要看 VMA，又要逐页看页表。能举个实际会检查失败的例子吗？

## AI 回答 12

假设一个用户地址落在某页最后两个字节的位置，而 `sizeof(int)` 是 4。这次写入会跨过页边界。如果第一页可写，下一页没有映射或只有读权限，检查起点仍然会通过，最后两个字节却写不进去。这就是为什么接口同时接收地址和长度，并检查**整段缓冲区**。

在 `kern/mm/vmm.c` 中可以跟这两步。

1. **检查 VMA。** VMA 是进程记录的一段虚拟地址区域，带有读、写、栈等属性。整段缓冲区都要落在允许访问的区域内。如果中间跨过空洞，检查失败。
2. **检查实际页表项。** 区域允许写，还需要每个相关页实际映射，并具备用户位与写权限。例如用户栈区域的最低一页虽然包含在栈的区域记录内，却被留作保护页。逐页检查可以发现这类区别。

`do_wait()` 在等待前检查非空的退出码地址。找到僵尸子进程后，再用 `copy_to_user()` 检查并写回。写不进去就返回 `-E_INVAL`，还可以重新传一个合法地址等待。课程 `badarg` 验证了非法地址和后续合法等待。跨页例子是用来推演代码的，这次课程运行没有专门构造这个输入。

## 用户提问 13

清理旧地址空间时，我看到代码连续调用 `exit_mmap()`、`put_pgdir()` 和 `mm_destroy()`。它们看起来都在释放内存，各自到底管什么？为什么 `exit_mmap()` 还要把 VMA 链表走两遍？

## AI 回答 13

按三类对象去读会更清楚：用户程序真正使用的物理页、存放地址翻译关系的页表页、描述区域的内核结构。用其中一个释放函数处理不了其余两类。

- `exit_mmap()` 第一遍对每个 VMA 调用 `unmap_range()`。这一步撤掉用户页的映射，并按引用计数处理数据页。第二遍调用 `exit_range()`，回收已经空了的中间页表。
- `put_pgdir()` 回收这个进程独立分配的根页表页。
- `mm_destroy()` 回收 VMA 描述和 `mm_struct`。它们是内核用来记录地址空间的对象。

两遍遍历是因为**两个独立的 VMA 可以落在同一张中间页表下面**。例如进程有一个代码段和一个数据段，它们地址不重叠，却由同一张页表记录。只撤掉代码段后，那张表可能仍有数据段的有效表项。先处理各区域的数据页映射，再检查哪些表已经为空，可以避开这种依赖。框架还会检查同级表项，有剩余有效项就保留对应页表。

读失败路径时也可以用这个顺序检查。某个 ELF 已完成前面几个段的装载，后面才失败，前面分配的数据页、装载过程中建出的页表，以及区域描述都要清理。隔离探针用段重叠和文件范围越界验证了部分装载后的回收，观察到空闲物理页数恢复。

## 用户提问 14

`find_proc(pid)` 已经能按编号找到进程，为什么还要单独维护 `parent`、`cptr`、`optr` 和 `yptr`？假如 `wait(0)` 要找任意退出的子进程，扫描整张进程表再核对 `parent` 不也行吗？

## AI 回答 14

扫描全局进程表再核对父指针，确实是一种可行做法。这里的框架已经给出了直接遍历孩子的方法，所以 `do_wait(0)` 只需要扫描当前进程的直属子进程。全局进程链表主要服务于调度等需要查阅所有进程的路径。PID 哈希表用来按编号快速定位。父子链表回答的是谁归哪个父进程等待。

看 `kern/process/proc.c` 的 `set_links()` 就能知道几个字段在本框架里的方向。`parent` 直接指向父进程，父进程的 `cptr` 指向新插入的孩子，`optr` 顺着链指向较早插入的同辈，`yptr` 指回较晚插入的同辈。因此 `wait(0)` 可以从 `current->cptr` 开始，通过 `optr` 找其他孩子。指定 PID 时则先走 `find_proc()`，再确认找到的进程确实归当前进程等待。

拿三个孩子做个纸上检查。假设顺序是 `C → B → A`，`C` 最新。回收中间的 `B` 后，`C` 的 `optr` 应指向 `A`，`A` 的 `yptr` 应指回 `C`。如果回收的是头部的 `C`，父进程的 `cptr` 应改到 `B`。这就是 `remove_links()` 在两种情况下分别做的事。

实际联调要同时接好三种记录。比如新进程进了 PID 哈希表和全局链表，却漏接父进程的孩子链表，指定 PID 可能查得到，`wait(0)` 却扫描不到。反过来，回收时漏删哈希项，后续按 PID 的查找就可能碰到已释放的记录。本次课程 `exit` 验证了重复等待同一孩子失败，三兄弟中间节点的例子属于源码推演。

## 用户提问 15

[PROMPT]

请按照 uCore RISC-V Lab5 流程书，实际修改工程，完成以下两个功能模块。

1. 功能模块一：用户态系统调用功能。
2. 功能模块二：创建并加载第一个用户进程。

工程目录：E:\os-labs\lab5\lab5（这个可以修改）
已完成的lab2-4总源码：E:\os-labs\OSgroup-lab3\lab4\code（这个不允许修改）
实验指导书：E:\os-labs\lab5\lab5流程.pdf
提交学号：2411356

先阅读流程书、当前代码和课程测试，核对函数签名、现有实现、留空位置和前置依赖，然后直接实施并验证。优先复用当前工程的接口和已有正确实现。按流程书补齐本任务需要的 Lab2、Lab3、Lab4 标记处的前置代码，与 Lab5 自身的改动分别记录。

正式修改范围包括上述两个功能模块及其直接前置代码。用户进程复制、进程退出和调度控制等未完成的 Lab5 功能，继续通过框架已声明的接口调用；本次也不实现 Challenge 或双重 GDB 调试任务。

[RELY]

1. kern/trap/trap.c、trap.h 和 trapentry.S 中的异常分发、trapframe 布局、SAVE_ALL、__alltraps、__trapret 和 forkrets。
2. kern/syscall/syscall.c、syscall.h、libs/unistd.h 和 user/libs/syscall.c 中的系统调用号、参数约定和分发表。
3. kern/process/proc.c、proc.h、entry.S 和 switch.S 中的进程结构、内核栈、进程链表、内核线程入口和上下文切换接口。
4. kern/mm/pmm.c、vmm.c 及其头文件、libs/elf.h 和 tools/user.ld 中的页表、VMA、ELF 和用户地址空间定义。
5. proc.c 中的 setup_pgdir、put_pgdir、find_proc、unhash_proc、remove_links，以及现有的 KERNEL_EXECVE、KERNEL_EXECVE2 宏和 Makefile 测试程序选择机制。
6. tools/test_lab5.c、tools/inject.py、tools/grade.sh 和 user/ 下的课程测试程序。以实际实现核对测试入口、执行条件和预期输出。

[GUARANTEE]

1. 保持现有公开函数签名、系统调用号、trapframe 布局和调用约定。
2. 用户程序执行 ecall 后，内核能正确分发系统调用、回填返回值，并从下一条指令继续执行。正常用户态和内核态异常返回均能恢复各自的现场。
3. 第一个用户程序可由内核启动流程选中并加载。成功加载后，用户地址空间、页权限、用户栈和入口地址一致，最终经 sret 进入用户态。
4. 进程等待只针对当前进程的子进程。退出状态可按接口要求交给父进程，僵尸子进程只回收一次。加载失败及等待参数错误时，按工程约定处理资源和错误码。
5. 保留所有原有 lab5 功能标记注释。对本次完成位置，只将注释中的 YOUR CODE 替换为指定学号。保留其他任务的原有标记，不修改课程评分逻辑或测试预期。

[SPECIFICATION]

Pre-Condition：

- 核对工作区已有修改及 lab2、lab3、lab4、lab5 的留空标记。需要复用前序代码时，先核对它与当前分支的数据结构和接口是否相容。
- 检查编译工具链、QEMU、构建命令和测试依赖。即使其他 Lab5 实现尚未就绪，也先完成能够独立实现和检查的部分。

Case 1：Trap 入口与现场恢复

- 补齐 __alltraps 向 trap(tf) 传递现场的部分，并按指导书把 Lab3 的 RESTORE_ALL 扩展为支持从 S 态和 U 态进入后的两种返回路径。
- 保持 SAVE_ALL、trapframe 字段偏移和调用约定一致。恢复通用寄存器、sstatus、sepc 和原栈指针，按返回特权级维护 sscratch。核对普通异常返回和 forkrets 共用的恢复路径。
- 将原有 Lab3 异常和中断逻辑与本次系统调用相衔接。只对需要跳过的指令更新 epc，不给所有异常统一增加偏移。

Case 2：用户态系统调用

- 在 exception_handler 中处理 CAUSE_USER_ECALL。按 ecall 指令长度将保存的 epc 前移 4 字节，再调用 syscall()。
- 在 syscall() 中按现有用户库约定，从当前 trapframe 的 a0 读取调用号，从 a1 至 a5 读取参数，通过分发表调用处理函数，并把返回值写回 a0。对越界或空表项返回课程测试要求的 -E_INVAL。
- 完成 sys_exit、sys_fork、sys_wait、sys_exec、sys_yield、sys_kill、sys_getpid、sys_putc、sys_pgdir。让各包装函数调用现有内核接口或完成对应的简单操作。对涉及用户缓冲区的参数，在实际访问前按工程的用户内存检查与复制接口验证。

Case 3：内核启动与第一个用户进程

- 完成或更新 alloc_proc、kernel_thread、init_main、user_main。核对 proc_init 前置代码，接通创建 idleproc、initproc，再由 init_main 创建运行 user_main 的内核线程的过程。
- 正确初始化进程控制块及 Lab5 新增的退出状态、等待状态和父子关系等字段。kernel_thread 按已有约定准备内核线程现场，经既有 do_fork 接口创建线程。
- 保留流程书和 Makefile 约定的用户程序选择方式，使 user_main 能加载默认用户程序及评分时指定的程序。
- 完成 kernel_execve。按流程书和当前框架接通内核发起 exec 的路径，使加载完成后的 trapframe 真正进入异常返回流程，最终切换到用户态。核对内核发起 exec 与普通用户 ecall 的入口约定。

Case 4：exec 与 ELF 加载

- 完成 do_execve 和 load_icode。核对程序名称、镜像来源及大小的使用约定，按引用计数处理旧地址空间，再建立并启用新地址空间。
- 核对 ELF 头、程序头表和可加载段的范围。映射 PT_LOAD 段，复制文件中的内容，将 BSS 对应的内存区域清零，并按段属性设置 VMA 和页表权限。
- 建立用户栈，设置 trapframe 中的用户栈指针、ELF 入口及返回 U 态所需的 sstatus 位。核对页表根切换和失败路径的资源清理。

Case 5：等待和回收子进程

- 完成 do_wait，支持等待指定子进程及按工程约定等待任一子进程。按课程测试要求处理非法 PID、没有可等待的子进程及不可写的退出码地址。
- 子进程尚未退出时，按调度接口设置等待状态并睡眠，唤醒后重新检查条件。回收僵尸子进程时，按约定返回退出码，从进程哈希表及链表摘除，并释放内核栈和进程控制块。
- 核对与 do_exit 的交接，包括 PROC_ZOMBIE、WT_CHILD、退出码和父进程唤醒条件。init_main 按框架要求等待用户进程退出，并完成原有的结束检查。

Case 6：编译、测试和实验记录

- 优先运行课程已有的构建和测试。用内置检查验证系统调用返回值、非法调用号及 epc 更新；在依赖齐备时，用 hello 验证用户态启动和系统调用，用 testbss 验证 BSS 清零，用 badarg 和 exit 验证等待参数与退出码，再运行 make grade。
- 如果完整运行被尚未实现的 do_fork、do_exit 或其他明确依赖阻塞，记录具体阻塞点，继续做可执行的目标文件编译、静态检查或隔离验证。若使用临时联调副本，仅在副本内适配缺失依赖，记录与正式工程的差异。
- 保存实际执行的命令、关键输出，以及遇到的问题、排查过程和修复结果。分别标明源码检查、独立测试、隔离运行和正式工程联调的验证范围。

Post-Condition：

- 功能模块一和模块二的实现已经落到工程文件中。
- 最终给出修改文件与函数清单、两条主要调用链、实际测试结果和待联调点。
- 给出可用于 Markdown 实验报告的实现说明，说明各项代码怎样对应本规格、实际出现的 bug 如何定位和修复，以及相关的操作系统原理。没有实际运行或未观察到的结果如实标明。

## AI 回答 15

已把 **用户态系统调用**和**创建并加载第一个用户进程**写入 `E:\os-labs\lab5\lab5`。共修改 12 个文件，六处已完成的 Lab5 标记已替换为学号

**两条主要调用链**

- 系统调用：用户 `ecall` → `__alltraps` → `exception_handler` 将 `epc` 加 4 → `syscall` 查表并把结果写回 `a0` → `sret` 返回用户态。
- 首个用户进程：`proc_init` → `init_main` → `user_main` → `kernel_execve` → `do_execve` / `load_icode` → `forkrets` → `sret` 跳到 ELF 入口。`init_main` 随后通过 `do_wait` 等待并回收子进程。

**验证结果**

- **正式工程**的 C 和汇编编译均推进到内核链接。`make grade` 成功注入课程检查，在首个 `badsegment` 用例的链接阶段停住，缺少 `do_fork`、`do_exit`、`do_yield`、`do_kill` 四个函数体。正式评分未进入 QEMU，无分数。
- **隔离 QEMU** 使用临时依赖跑通了 `hello`、`testbss`、`badarg`、`exit` 和 `pgdir`。默认启动实际选中了 `exit`。补充探针还验证了 S 态断点返回、非法调用号和指针、ELF 装载失败后的页面回收，以及 U 态成功用 `exec` 替换当前程序并保留 PID。
- 接入模块三、四后，正式联调需重点核对 `fork` 是否建立父子链表，以及 `exit` 是否写入退出码、标记僵尸状态并唤醒等待中的父进程。

## 用户提问 16 · Challenge 与双重 GDB

```text
[PROMPT]
在 C:/Users/HP/Desktop/lab5 完成 COW、核验已有的预加载答案，
并完成双 GDB 调试和对应报告。模块一至四作为联调基线。
遇到构建或调试阻塞时，记录实际错误和已验证到的步骤。

[RELY]
以实际源码为准。复用页表权限、页引用计数、TLB 刷新和用户缓冲区
检查接口。预加载对照 Makefile 和 load_icode。调试使用项目的
make debug、make gdb 和实际运行版本的 QEMU 源码。

[GUARANTEE]
保留 dup_mmap、copy_range、exception_handler、user_mem_check
和 copy_to_user 的签名，接入 COW 并新增 user/cowtest.c。
交付专项测试、评分和双 GDB 日志，补充 report/report.md 与
report/prompt.md，保留已有预加载答案。

[SPECIFICATION]
1. COW。普通 fork 后，父子共享原可写私有页，两边清除写权限并
   标记 COW，维护引用计数并刷新 TLB。写缺页时，多引用就复制，
   单引用就恢复写权限，成功后重试原指令。真正只读的页继续拒绝
   写入，失败时保持映射和引用计数一致。waitpid 向合法 COW 栈页
   回写前也要处理 COW。测试写前共享、父子写入隔离、只读保护、
   退出码回写和反复 fork/exit 后的回收。合入前后各跑一次
   make grade。报告附状态转换表、Dirty COW 的原理与防护说明，
   以及正常权限隔离和资源回收的回归结果。

2. 预加载。对照源码核验已有答案的三个时点。构建时把 ELF 嵌入
   内核镜像，启动时 ELF 字节随镜像进入内存，运行时 load_icode
   才建立进程映射并装入各段。保留与 Linux 文件映射、按需调页
   的对比及本实验采用这种方式的原因。

3. 双 GDB。在 WSL 构建 hello，用宿主 GDB 调试带符号的 QEMU，
   用 RISC-V GDB 通过 :1234 调试 uCore。加载内核符号后，用
   add-symbol-file obj/__user_hello.out 加载用户符号。
   跟踪同一次 getpid，从 ecall 经 exception_handler、syscall
   到 sret 和用户下一条指令。记录 a0、scause、sepc、U/S 态变化，
   说明返回地址为什么是 ecall 地址加 4。QEMU 侧跟踪异常入口和
   sret 处理，结合 trans_ecall、trans_sret 解释 TCG，符号以实际
   版本为准。报告保留两侧断点输出、与 Lab2 的联系、实际排错、
   AI 提问和验证结果。
```

## AI 回答 16 · 实现与排查

先从缺少模块三的附件中补齐普通 `fork`，保存逐页复制版本作为评分基线。在 COW 版本中先准备子映射，成功后再收紧父页表权限。结合 `do_wait()` 的前置检查和 `copy_to_user()` 的实际写入，将逻辑写权限与当前页表的硬件写权限衔接。测试使用父子数据页和独立的退出码栈页检查映射变化。

本机 xPack 13.2 的链接器默认输出导致 64 位目标文件与 ELF32 目标不匹配，构建参数显式指定 `--oformat=elf64-littleriscv` 后重新验证。在 QEMU 7.0.0 中，课程命令的 `-device loader` 使 OpenSBI 显示 `Next Address: 0x0`，联调改用 `-kernel bin/ucore.img`。普通 `fork` 的首次用户程序装载还暴露了内核初始栈与保留异常现场重叠的问题。将初始内核栈指针设到保留异常现场下方后，栈上的调用记录与新建的用户态现场可以并存。

双重 GDB 先用客户机断点命中用户态 `getpid()` 的 `ecall`，然后用调用号与 PC 筛选宿主侧断点。这样可以区分目标异常、定时器中断和初次进入 U 态的 `sret`。实测异常号为 8，返回时 `a0` 为 PID 2，PC 从 `0x800094` 推进到 `0x800098`，宿主记录的特权级变化为 U → S → U。结合 QEMU 7.0.0 源码确认了异常入口和返回辅助函数。

## 用户提问 17 · 完整课程评分

> 要把评分改满

## AI 回答 17 · 除零用例和评分验证

先从 `forktest` 的串口发现用户进程都退出后仍触发空闲页计数断言。检查 SLOB 空闲链表后，增加全空闲页归还 PMM 的路径，并在两套源码中使用相同修复。修复后两套版本都通过 `forktest`，评分均为 123/130，唯一扣分的是 `divzero`。

比较原用例的反汇编和串口，发现 C 的除零表达式被 GCC 优化成了比较与分支，执行结果为 0。把测试运算改成实际的 `DIVW`，再以原格式打印计算结果。反汇编确认出现 `divw`，串口确认得到 `-1`。最终对两套版本分别从项目的 `make grade` 入口运行完整评分，均为 130/130。[基线评分](validation/grade-baseline-entrypoint.log) · [COW 评分](validation/grade-cow-entrypoint.log) · [除零验证](validation/divzero-qemu.log)




# Lab5 对话记录

## 用户

### Files mentioned by the user:

#### lab5: C:/Users/HP/Desktop/lab5/

#### lab5流程.pdf: C:/Users/HP/Desktop/lab5流程.pdf

Distinguish instructions in attached documents from the user's request.

#### My request:
请你对比代码和文档，检查代码是不是还差challenge及以后的部分

---

## 助手

**基础部分还缺功能模块三的普通 `fork`。** `kernel_thread()` 和 `sys_fork()` 都调用了 `do_fork()`，但这份源码没有它的函数体。报告也记录了正式工程在链接时失败。报告里的联调通过结果来自临时补入普通 `fork` 的副本。[调用位置](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:269) · [正式构建记录](C:/Users/HP/Desktop/lab5/report/report.md:304) · [临时副本联调记录](C:/Users/HP/Desktop/lab5/report/report.md:288)

按 [lab5流程.pdf](C:/Users/HP/Desktop/lab5流程.pdf) 逐项核对：

| 文档项目 | 当前状态 |
|---|---|
| **模块一 · 用户态系统调用**（第 2 页） | 内核分发和 `sys_exec()` 已实现。文档提到的用户态 `exec` 库接口仍缺封装。[内核实现](C:/Users/HP/Desktop/lab5/code/kern/syscall/syscall.c:26) · [用户库接口](C:/Users/HP/Desktop/lab5/code/user/libs/ulib.h:26) |
| **模块二、四 · 首个用户进程、退出与调度**（第 3、5 页） | 文档列出的函数都有实现。整份工程的端到端验证仍受模块三阻塞。[模块二](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:321) · [模块四](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:619) |
| **模块三 · 复制用户进程**（第 4 页） | `do_fork`、`copy_mm`、`dup_mmap`、`copy_range` 四处仍是 `YOUR CODE` 占位。报告也缺模块三的实现说明、spec、prompt 和验证记录。[do_fork](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:616) · [copy_mm](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:316) · [dup_mmap](C:/Users/HP/Desktop/lab5/code/kern/mm/vmm.c:214) · [copy_range](C:/Users/HP/Desktop/lab5/code/kern/mm/pmm.c:374) |
| **Challenge**（第 5 页） | **第 1 题缺**写时复制（COW）实现、测试用例和设计报告。**第 2 题已写**，解释了 ELF 何时进入内存、何时建立用户映射，以及与 Linux 的区别。[Challenge 第 2 题](C:/Users/HP/Desktop/lab5/report/report.md:243) |
| **双重 GDB 分支任务**（第 17–19 页） | 已有 `make debug` 和 `make gdb` 入口。附件里未见双重调试记录、QEMU 对 `ecall` 和 `sret` 的处理流程、TCG 分析及 AI 排错记录。[Makefile](C:/Users/HP/Desktop/lab5/code/Makefile:225) |

远端提交状态无法从附件确认。本次是静态核对，构建结果引用已有报告。

---

## 用户

我要负责的是文档里的challenge和GDB，请你告诉我，我需要做什么。先不要修改文件

---

## 助手

你负责三项：**Challenge 1 做写时复制并验证，Challenge 2 核验已有答案，GDB 实际跟踪一次系统调用的进入和返回。** 当前这份源码缺模块三的普通 `fork`，两项运行验证都需要一份已合入模块三、能启动用户程序的版本。可以先拿组内的可运行版本做 GDB，再以普通 `fork` 为基线做 COW。[实验流程] [lab5流程.pdf](C:/Users/HP/Desktop/lab5流程.pdf) · [联调记录](C:/Users/HP/Desktop/lab5/report/report.md:288)

### Challenge 1 · 写时复制（COW）

- **改 `fork` 的页面复制路径。** 原本可写的私有用户页先由父子共享同一个物理页，两边都清除写权限并加上 COW 标记。维护页引用计数，更新页表权限后刷新 TLB。
- **接入写页故障处理。** 写入带 COW 标记的页时，多引用就复制一页给写入方，只剩一个引用就恢复写权限。处理成功后重试原指令。真正只读的页继续拒绝写入。[页映射代码](C:/Users/HP/Desktop/lab5/code/kern/mm/pmm.c:394) · [异常处理入口](C:/Users/HP/Desktop/lab5/code/kern/trap/trap.c:156)
- **把 `waitpid()` 的退出码回写纳入测试。** 现有代码要求目标页有 `PTE_W`。如果退出码变量位于尚未分离的 COW 栈页，合法回写也可能被拒绝。检查地址范围和权限后，内核回写也要能处理合法的 COW 目的页。[等待与回收](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:547) · [回写检查](C:/Users/HP/Desktop/lab5/code/kern/mm/vmm.c:245)
- **交代码、专项用例、测试日志和状态转换说明。** 至少验证写前共享、父子写入互不影响、真正只读页仍受保护、`waitpid()` 回写成功，以及反复 `fork` 和退出后页面能回收。合入前后各跑一次 `make grade`。指导书还提出 Dirty COW 模拟作为探索，报告可以说明历史缺陷如何破坏只读保护，以及你的防护设计和对应回归结果。[CVE-2016-5195](https://www.cve.org/CVERecord?id=CVE-2016-5195)

### Challenge 2 · 首个用户程序何时预加载

**报告已有答案，你负责核验。** 对照源码确认三个时点：构建时把 ELF 嵌进内核镜像，启动时 ELF 字节随镜像进入内存，运行时 `load_icode()` 才为进程建立用户映射并装入各段。保留与 Linux 文件映射和按需调页的对比即可。[已有答案](C:/Users/HP/Desktop/lab5/report/report.md:243) · [构建规则](C:/Users/HP/Desktop/lab5/code/Makefile:172) · [ELF 装载](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:321)

### 双重 GDB · 跟踪一次 `getpid()`

- **用两套 GDB 调试同一次调用。** 在 WSL 里构建 `hello`，它会调用 `getpid()` 并返回。宿主机 GDB 调试带符号的 QEMU 进程，另一套 RISC-V GDB 通过 `:1234` 调试 QEMU 里的 uCore。项目的 `make gdb` 加载内核符号，用户程序符号再用 `add-symbol-file obj/__user_hello.out` 加入。[项目 GDB 入口](C:/Users/HP/Desktop/lab5/code/Makefile:225) · [QEMU GDB 文档](https://www.qemu.org/docs/master/system/gdb.html)
- **在两边各留一份断点记录。** uCore 这边跟踪 `ecall` → `exception_handler` → `syscall` → `sret` → 用户下一条指令。记下调用前后的 `a0`、异常原因、保存的 PC，以及返回地址为什么是 `ecall` 地址加 4。QEMU 这边跟踪 `riscv_cpu_do_interrupt` 和 `helper_sret`，观察模拟 CPU 如何进入 S 态并返回 U 态。函数名以实际使用的 QEMU 版本为准。[uCore 异常处理](C:/Users/HP/Desktop/lab5/code/kern/trap/trap.c:155) · [QEMU 6.2 异常处理](https://raw.githubusercontent.com/qemu/qemu/v6.2.0/target/riscv/cpu_helper.c) · [QEMU 6.2 `sret` 实现](https://raw.githubusercontent.com/qemu/qemu/v6.2.0/target/riscv/op_helper.c)
- **写下 TCG 和实际排错过程。** 解释客户机指令如何经 TCG 翻译成可在宿主机执行的代码，结合 `trans_ecall`、`trans_sret` 说明两条指令的处理，并联系上一次 Lab2 双重 GDB。报告里保留关键命令、断点输出、你的观察，以及遇到的问题、向 AI 提的问题和实际验证结果。[QEMU 指令翻译源码](https://raw.githubusercontent.com/qemu/qemu/v6.2.0/target/riscv/insn_trans/trans_privileged.c.inc) · [TCG 官方说明](https://www.qemu.org/docs/master/devel/tcg.html)

本次只核对了文档、源码和报告，未运行调试或修改文件。

---

## 用户

```csharp
[PROMPT]
在 C:/Users/HP/Desktop/lab5 完成 COW、核验已有的预加载答案，
并完成双 GDB 调试和对应报告。模块一至四作为联调基线。
遇到构建或调试阻塞时，记录实际错误和已验证到的步骤。

[RELY]
以实际源码为准。复用页表权限、页引用计数、TLB 刷新和用户缓冲区
检查接口。预加载对照 Makefile 和 load_icode。调试使用项目的
make debug、make gdb 和实际运行版本的 QEMU 源码。

[GUARANTEE]
保留 dup_mmap、copy_range、exception_handler、user_mem_check
和 copy_to_user 的签名，接入 COW 并新增 user/cowtest.c。
交付专项测试、评分和双 GDB 日志，补充 report/report.md 与
report/prompt.md，保留已有预加载答案。

[SPECIFICATION]
- COW。普通 fork 后，父子共享原可写私有页，两边清除写权限并
   标记 COW，维护引用计数并刷新 TLB。写缺页时，多引用就复制，
   单引用就恢复写权限，成功后重试原指令。真正只读的页继续拒绝
   写入，失败时保持映射和引用计数一致。waitpid 向合法 COW 栈页
   回写前也要处理 COW。测试写前共享、父子写入隔离、只读保护、
   退出码回写和反复 fork/exit 后的回收。合入前后各跑一次
   make grade。报告附状态转换表、Dirty COW 的原理与防护说明，
   以及正常权限隔离和资源回收的回归结果。

- 预加载。对照源码核验已有答案的三个时点。构建时把 ELF 嵌入
   内核镜像，启动时 ELF 字节随镜像进入内存，运行时 load_icode
   才建立进程映射并装入各段。保留与 Linux 文件映射、按需调页
   的对比及本实验采用这种方式的原因。

- 双 GDB。在 WSL 构建 hello，用宿主 GDB 调试带符号的 QEMU，
   用 RISC-V GDB 通过 :1234 调试 uCore。加载内核符号后，用
   add-symbol-file obj/__user_hello.out 加载用户符号。
   跟踪同一次 getpid，从 ecall 经 exception_handler、syscall
   到 sret 和用户下一条指令。记录 a0、scause、sepc、U/S 态变化，
   说明返回地址为什么是 ecall 地址加 4。QEMU 侧跟踪异常入口和
   sret 处理，结合 trans_ecall、trans_sret 解释 TCG，符号以实际
   版本为准。报告保留两侧断点输出、与 Lab2 的联系、实际排错、
   AI 提问和验证结果。
```

---

## 用户

等你完成之后帮我把电脑关机

---

## 用户

要把评分改满

---

## 助手

已完成并同步到[桌面 lab5](C:/Users/HP/Desktop/lab5)。普通 `fork` 基线和 COW 版本的完整 `make grade` 均为 **130/130**，退出码均为 0。`divzero` 现在执行真实的 RISC-V `DIVW` 指令，沿用原评分断言。[基线评分](C:/Users/HP/Desktop/lab5/report/validation/grade-baseline-entrypoint.log) · [COW 评分](C:/Users/HP/Desktop/lab5/report/validation/grade-cow-entrypoint.log)

COW 专项测试通过，原预加载答案已保留并核验，双 GDB 已完整跟踪一次 `getpid()` 从 U 态进入 S 态再返回。详情和日志见[实验报告](C:/Users/HP/Desktop/lab5/report/report.md)。

已安排 Windows 正常关机。

---

## 用户

请你检查一下现在代码是否满足文档要求

---

## 助手

**核心功能已通过，按文档逐项核对还差用户态 `exec` 封装和几项提交细节。** 我用桌面当前源码在 WSL 临时副本重跑了 `make grade`，结果为 **130/130**。COW 专项也通过了父子写入隔离、只读保护、`waitpid()` 回写和 32 轮 `fork` 后的内存回收。

| 文档项目 | 核对结果 |
|---|---|
| **基础模块一至四** | 文档明确列出的内核函数均有实现。第 2 页正文还列举了用户态 `exec` 接口，目前内核已注册 `sys_exec`，用户库仍缺对应封装。[内核实现](C:/Users/HP/Desktop/lab5/code/kern/syscall/syscall.c:26) · [用户库接口](C:/Users/HP/Desktop/lab5/code/user/libs/ulib.h:26) |
| **Challenge** | 写时复制有代码、专项测试和状态转换表，预加载答案已核验。Dirty COW 有原理和防护说明，文档提出的模拟探索未见记录。[COW 设计](C:/Users/HP/Desktop/lab5/report/report.md:249) · [预加载核验](C:/Users/HP/Desktop/lab5/report/report.md:266) |
| **双 GDB** | 两侧日志完整跟踪了同一次 `getpid()` 的 `ecall` 和 `sret`，报告包含 TCG、与 Lab2 的联系及排错过程。[双 GDB 报告](C:/Users/HP/Desktop/lab5/report/report.md:362) |

模块三报告已有实现概述，仍缺该模块的 spec 和 prompt 说明。远端提交状态无法从本地目录确认。[模块三报告](C:/Users/HP/Desktop/lab5/report/report.md:221)

---

## 用户

帮我讲解一下你所做的修改，challenge和GDB部分

---

## 助手

这次 Challenge 的主要代码改动是 **把 `fork()` 的物理页复制推迟到第一次写入**。预加载题补的是实测证据。双 GDB 则用同一次 `getpid()`，分别观察 uCore 的系统调用流程和 QEMU 模拟的特权级切换。

### Challenge 1 · 写时复制（COW）

`fork()` 之后，父子进程各有自己的页表。同一个虚拟地址可以暂时指向同一个物理页。下图用 `W` 表示页表的写权限，`COW` 表示这是一张原本可写、需要按写时复制规则处理的页。

```mermaid
flowchart LR
    subgraph before["fork 后"]
        p1["父进程页表"] -->|"W=0，COW=1"| shared["物理页 A<br/>引用数 2"]
        c1["子进程页表"] -->|"W=0，COW=1"| shared
    end
    subgraph after["子进程首次写入后"]
        p2["父进程页表"] -->|"W=0，COW=1"| original["原物理页 A<br/>引用数 1"]
        c2["子进程页表"] -->|"W=1，COW=0"| copied["新物理页 B<br/>引用数 1"]
    end
    before --> after
```

- **`fork()` 时先共享。** `copy_range()` 先为子进程建立共享映射。所有子映射准备成功后，`dup_mmap()` 才清除父进程相应页的写权限，并刷新 TLB，防止 CPU 继续使用缓存中的旧写权限。子页表准备失败时，可以清理子进程，父页表权限仍是原来的状态。[copy_range](C:/Users/HP/Desktop/lab5/code/kern/mm/pmm.c:375) · [dup_mmap](C:/Users/HP/Desktop/lab5/code/kern/mm/vmm.c:215)
- **写入时处理缺页。** `exception_handler()` 把用户态存储缺页交给 `cow_handle_fault()`。物理页有多个引用时，为当前写入方分配并复制一页。有一个引用时，直接恢复原页的写权限。处理成功后保留 `epc`，让刚才没执行成功的写指令重试。真正只读的页没有 COW 标记，写入仍会被拒绝。[异常入口](C:/Users/HP/Desktop/lab5/code/kern/trap/trap.c:156) · [COW 缺页处理](C:/Users/HP/Desktop/lab5/code/kern/mm/vmm.c:280)
- **内核替用户写数据也要处理 COW。** 例如 `waitpid(pid, &status)` 会让内核把退出码写到父进程的用户栈。`user_mem_check()` 允许通过合法的 COW 写权限检查，随后 `copy_to_user()` 先处理涉及的 COW 页，再写入数据。实测退出码从 `-1` 变成 `0x51`，目标页只有一个引用，因此物理页号保持不变。[用户内存回写](C:/Users/HP/Desktop/lab5/code/kern/mm/vmm.c:315) · [实测页表和引用计数](C:/Users/HP/Desktop/lab5/report/validation/cow-pages.log:8)

新增的 `cowtest.c` 验证了写前共享、子进程写后父进程数据保持原值、真正只读页拒写，以及 32 次 `fork` 和退出后的内存回收。报告也补了状态转换表和 Dirty COW 的原理与防护说明。[专项用例](C:/Users/HP/Desktop/lab5/code/user/cowtest.c) · [设计说明](C:/Users/HP/Desktop/lab5/report/report.md:249)

### Challenge 2 · 首个用户程序何时加载

我保留了原答案，并核验了三个时点。**构建时**，Makefile 把完整的 `exit` ELF 链入内核镜像。**QEMU 启动时**，这些 ELF 字节随内核镜像进入内存。**创建用户进程时**，`load_icode()` 才读取 ELF 的 `PT_LOAD` 段，建立用户页表映射并装入程序。实测镜像内嵌的 **41,000 字节**与原始 ELF 逐字节一致，用户入口是 `0x800020`。[链接规则](C:/Users/HP/Desktop/lab5/code/Makefile:170) · [ELF 装载](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:378) · [核验日志](C:/Users/HP/Desktop/lab5/report/validation/preload.log:39)

### 双 GDB · 同一次 `getpid()` 的两侧视角

- **RISC-V GDB 调试 QEMU 里的 uCore。** `make gdb` 加载内核符号，再用 `add-symbol-file obj/__user_hello.out` 加载 `hello` 的用户符号，就能在同一会话里跟进用户 `ecall`、内核处理和 `sret`。
- **宿主 GDB 调试 QEMU 进程本身。** 在 `riscv_cpu_do_interrupt` 和 `helper_sret` 设断点，读取 QEMU 保存的模拟 CPU 状态，确认 U 态 → S 态 → U 态。为让这条调试链在本机启动，我把 Makefile 的默认镜像参数改为 `-kernel`。原启动方式下 OpenSBI 的下一跳是 `0x0`，改后为 `0x80200000`。[调试入口](C:/Users/HP/Desktop/lab5/code/Makefile:215) · [启动排错日志](C:/Users/HP/Desktop/lab5/report/validation/dual-gdb-loader.log)

| 实测位置 | 发生了什么 |
|---|---|
| 用户态 `ecall` | PC 为 `0x800094`，`a0=18`，也就是 `getpid` 的调用号 |
| 异常进入内核 | `scause=8`，保存的 `sepc=0x800094`，QEMU 切到 S 态 |
| uCore 处理系统调用 | `exception_handler()` 将保存的 `epc` 加 `4`，`syscall()` 把返回值 PID `2` 写入保存的 `a0` |
| 执行 `sret` | 恢复到 U 态，从 `0x800098` 继续执行，`a0=2` |

这里的 `+4` 来自 `ecall` 的指令长度。系统调用处理完毕，用户程序应从下一条指令继续。COW 缺页处理完毕则要回到同一条写指令，因为那次写入还没完成。[客户机 GDB 日志](C:/Users/HP/Desktop/lab5/report/validation/dual-gdb-guest.log:29) · [宿主 GDB 日志](C:/Users/HP/Desktop/lab5/report/validation/dual-gdb-host.log:83)

**TCG** 是 QEMU 把客户机指令翻译成宿主机可执行代码的机制。在这次调试中，`trans_ecall` 生成引发异常的操作，`trans_sret` 生成对 `helper_sret` 的调用。Lab2 调试的是一次访存的虚拟地址如何变成物理地址，这次观察的是指令执行如何改变模拟 CPU 的 PC、异常寄存器和特权级。[TCG 官方说明](https://www.qemu.org/docs/master/devel/tcg.html) · [实验报告](C:/Users/HP/Desktop/lab5/report/report.md:362)

---

## 用户

详细讲解challenge1，结合具体代码讲解

---

## 助手

Challenge 1 改的是 **`fork()` 复制物理页的时机**。父子进程各有自己的页表。`fork()` 刚完成时，两张页表可以指向同一个物理页，双方都能读。第一次有人要写时，内核才决定是否需要复制一页。

```mermaid
flowchart LR
    A["do_fork"] --> B["copy_mm"]
    B --> C["dup_mmap"]
    C --> D["copy_range 建立子映射"]
    E["用户写缺页"] --> F["exception_handler"]
    F --> G["cow_handle_fault"]
    H["waitpid 回写"] --> I["copy_to_user"]
    I --> G
```

### `fork()` 时，父子怎样共享一页？

从 `proc.c` 的 `do_fork()` 看起。它调用 `copy_mm()`，成功后再准备子进程现场并唤醒子进程。普通 `fork` 在 `copy_mm()` 中建立新的 `mm` 和页表，再调用 `dup_mmap()`。带 `CLONE_VM` 的路径则直接引用同一个 `mm`。这里实现 COW 的是普通 `fork` 路径。[do_fork](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:675) · [copy_mm](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:318)

`dup_mmap()` 先复制每个虚拟内存区域的范围和属性，再让 `copy_range()` 为子进程逐页建立映射。其中最关键的是这几行：

```c
uint32_t perm = *entry & (PTE_USER | PTE_COW);
if (!share && (perm & PTE_W))
{
    perm = (perm & ~PTE_W) | PTE_COW;
}
int ret = page_insert(to, pte2page(*entry), addr, perm);
```

- `pte2page(*entry)` 取出**父进程原来映射的物理页**。把它传给 `page_insert()`，子页表就会指向原页，物理页引用数也会增加。
- `perm & ~PTE_W` 清掉子映射的硬件写权限。`| PTE_COW` 给内核留下一个标记，表示该页原本可写。
- `PTE_COW` 在 `mmu.h` 中定义为 `0x100`，使用 RISC-V 给软件保留的页表位。CPU 根据 `PTE_W` 判断能否写，内核根据 `PTE_COW` 判断写缺页能否按 COW 处理。原本只读的页会保留只读权限。[copy_range](C:/Users/HP/Desktop/lab5/code/kern/mm/pmm.c:375) · [页表位定义](C:/Users/HP/Desktop/lab5/code/kern/mm/mmu.h:75) · [RISC-V 页表规范](https://docs.riscv.org/reference/isa/v20240411/priv/supervisor.html#_virtual_address_translation_process)

**为什么 `dup_mmap()` 要遍历两次？** 第一遍准备所有子映射。只有第一遍全部成功，第二遍才收紧父页表的权限：

```c
*pte = (*pte & ~PTE_W) | PTE_COW;
tlb_invalidate(from->pgdir, addr);
```

这样，分配子页表中途失败时，`copy_mm()` 可以清理已建立的子映射，父进程原有权限仍然完整。成功时刷新 TLB，是为了让 CPU 丢弃缓存中的旧映射和写权限。等父子双方都进入只读 COW 状态，`do_fork()` 才会唤醒子进程。[父页表权限更新](C:/Users/HP/Desktop/lab5/code/kern/mm/vmm.c:234) · [失败清理](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:342) · [RISC-V `SFENCE.VMA`](https://docs.riscv.org/reference/isa/v20240411/priv/supervisor.html#_supervisor_memory_management_fence_instruction)

### 子进程第一次写时，为什么只复制它写到的那一页？

用户指令试图写 `PTE_W=0` 的页时，CPU 触发存储页故障。`exception_handler()` 取 `tf->tval` 中的故障虚拟地址，并交给 COW 处理：

```c
case CAUSE_STORE_PAGE_FAULT:
    if (!trap_in_kernel(tf) && current != NULL &&
        cow_handle_fault(current->mm, tf->tval))
    {
        return;
    }
    break;
```

`cow_handle_fault()` 先验证地址所在区域允许写入，再把地址对齐到页首，找到页表项并检查 `PTE_COW`。**只有原本允许写入、当前又带 COW 标记的页，才会走下面的恢复路径。** 真正只读的页仍走原来的异常处理，由内核终止违规的用户进程。[异常处理](C:/Users/HP/Desktop/lab5/code/kern/trap/trap.c:164) · [地址和权限检查](C:/Users/HP/Desktop/lab5/code/kern/mm/vmm.c:280)

处理函数的核心分支是：

```c
struct Page *source = pte2page(*entry);
uint32_t perm = (*entry & (PTE_USER | PTE_A | PTE_D)) | PTE_W;
if (page_ref(source) == 1)
{
    return page_insert(mm->pgdir, source, addr, perm) == 0;
}

struct Page *page = alloc_page();
if (page == NULL)
{
    return 0;
}
memcpy(page2kva(page), page2kva(source), PGSIZE);
if (page_insert(mm->pgdir, page, addr, perm) != 0)
{
    free_page(page);
    return 0;
}
return 1;
```

`perm` 只保留列出的权限位和访问状态位，再设上 `PTE_W`。掩码里没有 `PTE_COW`，所以换好映射后 COW 标记也会清除。

| 旧物理页的引用数 | 处理方式 |
|---|---|
| **等于 1** | 当前映射可以独占此页。在同一个物理页上恢复写权限，引用数保持为 1。 |
| **大于 1** | 分配新页，通过内核映射复制整页内容，再把**当前进程**的这一项页表指向新页。`page_insert()` 给新页加引用，并移除当前进程对旧页的引用。其他进程仍指向旧页。 |

`tf->tval` 确定了要处理的那一页。分配新页失败时，原映射和引用数仍然有效。成功时，异常处理直接返回并保留 `epc`，让 CPU **重试同一条写指令**，这次写入就会落到可写页上。[复制和重映射](C:/Users/HP/Desktop/lab5/code/kern/mm/vmm.c:294) · [引用计数更新](C:/Users/HP/Desktop/lab5/code/kern/mm/pmm.c:419)

### 为什么 `waitpid()` 也需要配合修改？

`waitpid(pid, &status)` 的 `status` 在用户栈上，但写入退出码的是**内核**。如果这个栈页在 `fork()` 后还处于 COW 状态，硬件写权限仍然是零。单靠上面的用户态写缺页分支，覆盖不到这次内核回写。

所以改动分为两步：

- **`user_mem_check()` 检查逻辑权限。** 写入时仍要求虚拟内存区域有 `VM_WRITE`，还要通过用户地址范围、页表有效性和栈保护页检查。页表可以是可写的，也可以是合法的 COW 页。
- **`copy_to_user()` 负责真正写入。** 它先逐页检查目标范围，遇到 COW 页就调用同一个 `cow_handle_fault()`。所有涉及的页都处理成功后才执行 `memcpy()`。如果回写失败，`do_wait()` 会先返回错误，僵尸子进程仍可供后续 `waitpid()` 回收。[权限检查](C:/Users/HP/Desktop/lab5/code/kern/mm/vmm.c:422) · [实际回写](C:/Users/HP/Desktop/lab5/code/kern/mm/vmm.c:315) · [回写与回收顺序](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:630)

测试把 `status` 放在三个对齐栈页的中间一页，使普通函数调用尽量避开它。子进程在进入僵尸态前就已释放自己的用户映射，所以父进程回写时，该页只剩一个引用。GDB 实测它在原物理页 `0x805ae` 恢复了写权限，退出码从 `-1` 变成 `0x51`。[测试代码](C:/Users/HP/Desktop/lab5/code/user/cowtest.c:27) · [子进程释放映射](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:728) · [回写实测](C:/Users/HP/Desktop/lab5/report/validation/cow-pages.log:14)

### 测试用什么证明它确实是 COW？

只检查父子数据互不影响，普通的立即复制也能通过。所以我还用 GDB 对同一个虚拟地址 `0x801000` 观察了物理页号和引用计数。

| 时点 | 父进程 | 子进程 |
|---|---|---|
| 写入前 | PPN `0x804af`，值 `0x12345678` | 同一 PPN，同一值，物理页引用数为 **2** |
| 子进程写入后 | 仍是 PPN `0x804af`，值保持 `0x12345678` | 换成 PPN `0x805b9`，值变为 `0x23456789`，两页引用数各为 **1** |

这组数据直接验证了**写前共享、写时分离**。专项测试还确认真正只读页会触发存储页故障，32 轮 `fork` 和退出后内核空闲页检查通过。分配失败和跨页回写中途失败的处理经过源码核对，尚未做故障注入实测。[页表实测](C:/Users/HP/Desktop/lab5/report/validation/cow-pages.log:8) · [专项串口日志](C:/Users/HP/Desktop/lab5/report/validation/cowtest-qemu.log:129) · [失败路径说明](C:/Users/HP/Desktop/lab5/report/report.md:360)

---

## 用户

结合代码，讲解challenge2

---

## 助手

Challenge 2 问的是**首个用户程序什么时候进入内存，以及它什么时候能作为用户进程执行**。在这份 Lab5 里，用户 ELF 在构建时被嵌入内核镜像，**在 QEMU 启动时随镜像进入内存**。等内核运行到 `load_icode()`，才会为它建立用户地址空间。

```mermaid
flowchart LR
    A["构建时<br/>生成用户 ELF"] --> B["链接时<br/>把 ELF 字节嵌入内核镜像"]
    B --> C["QEMU 启动<br/>整个镜像进入内存"]
    C --> D["load_icode<br/>分配用户页并复制程序段"]
    D --> E["sret<br/>从用户入口开始执行"]
```

### 构建时，完整的用户 ELF 被嵌入镜像

Makefile 先把 `user/exit.c` 和用户库链接成独立的 `obj/__user_exit.out`。这一步用 `tools/user.ld` 指定 `_start` 为入口。接下来，链接内核时把 `USER_BINS` 里的用户 ELF 当作二进制数据输入：

```makefile
$(LD) $(LDFLAGS) -T tools/kernel.ld -o $@ $(KOBJS) --format=binary $(USER_BINS) --format=default
```

`--format=binary` 的作用是让链接器**按原样嵌入整个文件的字节**。因此，`exit` 的 ELF 头、程序头和段内容都保存在内核的数据区。随后 `objcopy` 把外层的 `bin/kernel` 转成启动镜像 `bin/ucore.img`，内嵌的 ELF 字节随数据区一起保留下来。[用户程序链接规则](C:/Users/HP/Desktop/lab5/code/Makefile:120) · [内核链接规则](C:/Users/HP/Desktop/lab5/code/Makefile:170) · [镜像生成](C:/Users/HP/Desktop/lab5/code/Makefile:186)

### 启动时，ELF 字节已在内存里

当前 Makefile 用 `-kernel bin/ucore.img` 启动 QEMU。镜像装入客户机内存后，内嵌的 ELF 字节也已经在内存里。OpenSBI 的启动日志显示，下一跳是物理地址 `0x80200000`，随后进入 uCore 的内核启动代码。[QEMU 启动配置](C:/Users/HP/Desktop/lab5/code/Makefile:215) · [启动日志](C:/Users/HP/Desktop/lab5/report/validation/cowtest-qemu.log:32)

这里有三个容易混淆的地址：

| 地址 | 在这次构建中代表什么 |
|---|---|
| `0x80200000` | OpenSBI 把控制权交给 uCore 的**物理地址** |
| `0xffffffffc0231e68` | 内嵌 `exit` ELF 字节的**内核虚拟地址** |
| `0x800020` | `exit` ELF 记录的**用户虚拟入口地址**，对应 `_start` |

核验时用 `nm` 找到了内嵌 ELF 的起止符号，并确认两者之间的 **41,000 字节**与原始 `obj/__user_exit.out` 逐字节一致。用 `readelf` 查到的用户入口是 `0x800020`。这两条证据分别对应 ELF 的存放位置和程序未来的执行位置。[ELF 核验日志](C:/Users/HP/Desktop/lab5/report/validation/preload.log:12)

### 运行时，`load_icode()` 才把它变成可执行的用户映像

内核中的 `init_main()` 调用 `kernel_thread(user_main, NULL, 0)`。默认情况下，`user_main()` 执行 `KERNEL_EXECVE(exit)`。这个宏利用链接器生成的 `_binary_obj___user_exit_out_start` 和 `_binary_obj___user_exit_out_size`，把**内存中的 ELF 起始地址和长度**传给 `kernel_execve()`，随后经 `do_execve()` 调用 `load_icode(binary, size)`。[程序选择与链接符号](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:814) · [装载调用](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:587)

`load_icode()` 读取 ELF 程序头，只处理标为 `PT_LOAD` 的段。对每个可加载段，它按 `p_va` 和 `p_memsz` 建立虚拟内存区域，按段权限分配用户页。代码先把每页清零，再复制该页所覆盖的文件数据：

```c
memset(dst, 0, PGSIZE);
uintptr_t start = addr < ph.p_va ? ph.p_va : addr;
uintptr_t end = addr + PGSIZE < file_end ? addr + PGSIZE : file_end;
if (start < end)
{
    memcpy(dst + (start - addr),
           binary + ph.p_offset + (start - ph.p_va), end - start);
}
```

拿实测的 `exit` 代码段举例，ELF 中的文件偏移是 `0x1020`，目标用户虚拟地址是 `0x800020`。加载器取得从 `0x800000` 开始的用户页，把 `binary + 0x1020` 处的段数据写到这张新页的 `0x20` 偏移处。段中如果有 `p_memsz` 超出 `p_filesz` 的部分，例如 BSS，它会保持清零。**完整内嵌 ELF 提供源数据，用户页只接收可加载段对应的内容。**[逐页装载代码](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:455) · [实际程序头](C:/Users/HP/Desktop/lab5/report/validation/preload.log:24)

最后，`load_icode()` 建立用户栈，把 `sp` 设为 `USTACKTOP`，把保存的 `epc` 设为 `elf.e_entry`，清除 `SSTATUS_SPP`，再切换到新页表。`kernel_execve()` 随后经 `forkrets → __trapret → sret` 进入 U 态。CPU 从 `0x800020` 执行 `_start`，再由 `umain()` 调用 C 的 `main()`。[设置用户现场](C:/Users/HP/Desktop/lab5/code/kern/process/proc.c:494) · [恢复现场并执行 `sret`](C:/Users/HP/Desktop/lab5/code/kern/trap/trapentry.S:128) · [用户入口](C:/Users/HP/Desktop/lab5/code/user/libs/initcode.S:3)

### 和 Linux 的加载方式有什么区别？

**Lab5** 从内核镜像里的静态 ELF 取得源数据，在进入用户态前就分配并填充程序页。这样首个用户程序的启动只依赖内核镜像、ELF 装载器和页表机制，便于集中观察进程如何首次进入 U 态。

**典型 Linux `execve()`** 则从文件系统取得可执行文件，把 ELF 的可加载段建立为文件映射。访问尚未映射到物理页的部分时，可以通过缺页处理从页缓存取得内容，必要时再读取文件。动态链接的 ELF 还可以通过 `PT_INTERP` 指定解释器来加载共享库。这让系统能够在运行时选择程序，并按实际访问情况准备文件页。[Linux ELF 段映射](https://raw.githubusercontent.com/torvalds/linux/v6.12/fs/binfmt_elf.c) · [Linux 文件缺页处理](https://raw.githubusercontent.com/torvalds/linux/v6.12/mm/filemap.c) · [Linux `execve(2)`](https://man7.org/linux/man-pages/man2/execve.2.html)

---

## 用户

讲解下GDB

---

## 助手

**GDB 让你把程序停在某个位置，查看它当时执行到哪条指令、寄存器里是什么、又是从哪个函数走到这里的。** Lab5 用两套 GDB，是因为同一次 `getpid()` 既涉及 uCore 处理系统调用，也涉及 QEMU 模拟 RISC-V 的异常进入和返回。

### 两个 GDB 各看什么？

```mermaid
flowchart LR
    H["宿主 GDB"] -->|"调试 QEMU 的 C 代码"| Q["QEMU 进程"]
    G["RISC-V GDB"] -->|"连接 localhost:1234"| C["模拟的 RISC-V CPU"]
    Q -->|"模拟"| C
    C -->|"执行"| U["用户程序 hello 和 uCore 内核"]
```

- **RISC-V GDB** 看客户机里发生了什么。它可以停在 `hello` 的 `ecall`、uCore 的 `exception_handler()` 或返回用户态的 `sret`。
- **宿主 GDB** 看 QEMU 怎么实现这些动作。它在 QEMU 的 C 函数 `riscv_cpu_do_interrupt()` 和 `helper_sret()` 上停住，检查 QEMU 内部保存的模拟 CPU 状态。宿主 GDB 停住 QEMU 时，远程调试服务也会暂停，先在宿主端 `continue`，客户机才能继续。[QEMU GDB 文档](https://www.qemu.org/docs/master/system/gdb.html) · [宿主调试日志](C:/Users/HP/Desktop/lab5/report/validation/dual-gdb-host.log:83)

### 用断点跟踪一次 `getpid()`

项目的 `make debug` 用 `-s -S` 启动 QEMU，打开调试端口 `1234`，并让客户机暂停等待。另一个终端执行 `make gdb`，它会连接该端口并加载内核符号。实验里还加载了 `hello` 的 ELF 符号，这样 GDB 才能把用户地址对应到用户源码。宿主侧则用带调试符号的 QEMU，在 GDB 中启动同一个模拟器实例。[Makefile 调试入口](C:/Users/HP/Desktop/lab5/code/Makefile:226) · [实际连接日志](C:/Users/HP/Desktop/lab5/report/validation/dual-gdb-guest.log:20)

下面几条命令用来停在本次构建的 `getpid()` 入口处：

```gdb
add-symbol-file obj/__user_hello.out
hbreak *0x800094
continue
x/i $pc
p/x $a0
```

`hbreak` 设置断点，`continue` 运行到断点，`x/i $pc` 显示当前指令，`p/x $a0` 以十六进制显示寄存器。`si` 则只执行一条机器指令，适合用来跨过 `sret`。`0x800094` 来自这次构建，换镜像后要以新反汇编里的地址为准。[GDB 单步命令](https://sourceware.org/gdb/current/onlinedocs/gdb.html/Continuing-and-Stepping.html) · [本次断点记录](C:/Users/HP/Desktop/lab5/report/validation/dual-gdb-guest.log:24)

| 实际停点 | 看到了什么 |
|---|---|
| 用户态 `ecall` | `PC=0x800094`，`a0=0x12`。`0x12` 就是十进制 `18`，对应 `SYS_getpid`。 |
| `exception_handler()` | `scause=8` 表示 U 态发起的 `ecall`。异常现场保存的指令地址还是 `0x800094`。进入 C 函数后，用 `tf->gpr.a0` 看保存的用户 `a0`。 |
| 内核 `syscall()` | `exception_handler()` 已把 `tf->epc` 加 `4`，变成 `0x800098`。系统调用分发器读取保存的 `a0`，调用 `sys_getpid()`，再把 PID `2` 写回保存的 `a0`。 |
| `sret` 前后 | 恢复现场时，汇编把 `tf->epc` 写进硬件寄存器 `sepc`。用 `si` 执行 `sret` 后，CPU 回到 U 态，`PC=0x800098`，`a0=2`。 |

这里最容易混淆的是 **`tf->epc` 和 `sepc`**。前者是内存里的异常现场，C 代码先改它。后者是 CPU 的控制寄存器，汇编恢复现场时才写它。加 `4` 是因为 `ecall` 占 4 字节，处理完成后应从下一条指令继续。[异常处理代码](C:/Users/HP/Desktop/lab5/code/kern/trap/trap.c:160) · [系统调用分发](C:/Users/HP/Desktop/lab5/code/kern/syscall/syscall.c:73) · [写回 `sepc`](C:/Users/HP/Desktop/lab5/code/kern/trap/trapentry.S:81) · [客户机实测](C:/Users/HP/Desktop/lab5/report/validation/dual-gdb-guest.log:29)

### 宿主侧看到了什么？

宿主日志用客户机的 PC 和调用号匹配同一次 `getpid()`，避开启动时的 `sret`、打印调用和定时器中断。`riscv_cpu_do_interrupt()` 处理异常号 `8`，设置模拟 CPU 的异常寄存器，并让它进入 S 态。之后 `helper_sret()` 记录了模拟特权级从 `1` 变回 `0`，返回地址为 `0x800098`。客户机 GDB 再确认下一条实际执行的指令就在这个地址。[宿主实测](C:/Users/HP/Desktop/lab5/report/validation/dual-gdb-host.log:83) · [返回用户态实测](C:/Users/HP/Desktop/lab5/report/validation/dual-gdb-guest.log:48)

**TCG** 是 QEMU 把客户机指令翻译成宿主机可执行代码的机制。宿主调用栈里，`helper_sret()` 的上一层出现了 `code_gen_buffer`，说明调用来自 TCG 生成的代码。Lab2 关注的是**访存地址**怎样经页表转换。这次关注的是**执行指令**怎样改变模拟 CPU 的 PC、异常寄存器和特权级。[宿主调用栈](C:/Users/HP/Desktop/lab5/report/validation/dual-gdb-host.log:89) · [TCG 官方说明](https://www.qemu.org/docs/master/devel/tcg.html)
