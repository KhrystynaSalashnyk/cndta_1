#include <windows.h>
#include <iostream>
#include <string>
#include <vector>

// Функція для логіки дочірнього процесу
int runChild(int id, HANDLE hInheritedMutex) {
    // Відкриваємо іменований семафор (він уже створений предком)
    HANDLE hSemaphore = OpenSemaphoreA(SEMAPHORE_ALL_ACCESS, FALSE, "Global\\WorkLimitSemaphore");

    if (hSemaphore == NULL) {
        std::cerr << "Child " << id << ": Error opening semaphore " << GetLastError() << std::endl;
        return 1;
    }

    // Чекаємо дозволу від семафора (макс 3 одночасно)
    WaitForSingleObject(hSemaphore, INFINITE);

    // Використовуємо успадкований анонімний м'ютекс для синхронізації виводу

    WaitForSingleObject(hInheritedMutex, INFINITE);
    std::cout << "Process #" << id << " is running. PID: " << GetCurrentProcessId() << std::endl;
    Sleep(1500); // Імітація роботи
    ReleaseMutex(hInheritedMutex);

    // Звільняємо місце в семафорі
    ReleaseSemaphore(hSemaphore, 1, NULL);
    CloseHandle(hSemaphore);

    return 0;
}

int main(int argc, char* argv[]) {
    // --- ПЕРЕВІРКА: ДОЧІРНІЙ ЦЕ ПРОЦЕС ЧИ ГОЛОВНИЙ ---
    if (argc > 2) {
        int id = std::stoi(argv[1]);
        // Конвертуємо отриманий рядок назад у Handle
        HANDLE hInheritedMutex = (HANDLE)(uintptr_t)std::stoull(argv[2]);
        return runChild(id, hInheritedMutex);
    }

    // --- ЛОГІКА ГОЛОВНОГО ПРОЦЕСУ ---

    // 1. Singleton: Перевірка на унікальність екземпляра (Іменований м'ютекс)
    HANDLE hSingleInstance = CreateMutexA(NULL, TRUE, "Global\\UniqueMainProcessBoundary");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        std::cout << "Application already running. Exiting..." << std::endl;
        return 0;
    }

    // 2. Спадковість: Створюємо анонімний м'ютекс
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE; // Ключовий параметр для спадковості
    sa.lpSecurityDescriptor = NULL;

    HANDLE hAnonMutex = CreateMutex(&sa, FALSE, NULL);

    // 3. Семафор: Ліміт на 3 процеси
    HANDLE hSemaphore = CreateSemaphoreA(&sa, 3, 3, "Global\\WorkLimitSemaphore");

    // 4. Запуск 10 процесів
    std::vector<HANDLE> processes;
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH); // Отримуємо шлях до самого себе (.exe)

    std::cout << "Main: Launching 10 child processes..." << std::endl;

    for (int i = 1; i <= 10; ++i) {
        STARTUPINFOA si = { sizeof(si) };
        PROCESS_INFORMATION pi;

        // Аргументи: [0]=exe, [1]=ID, [2]=Handle анонімного м'ютекса
        std::string cmd = "\"" + std::string(path) + "\" " + std::to_string(i) + " " + std::to_string((uintptr_t)hAnonMutex);

        if (CreateProcessA(NULL, (LPSTR)cmd.c_str(), NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
            processes.push_back(pi.hProcess);
            CloseHandle(pi.hThread);
        }
    }

    // 5. Таймер: Чекаємо 5 секунд через Waitable Timer  
    HANDLE hTimer = CreateWaitableTimer(NULL, TRUE, NULL);
    LARGE_INTEGER liDueTime;
    liDueTime.QuadPart = -40000000LL; // 5000мс у форматі 100-нс
    SetWaitableTimer(hTimer, &liDueTime, 0, NULL, NULL, 0);

    std::cout << "Main: Waiting 5 seconds using Waitable Timer..." << std::endl;
    WaitForSingleObject(hTimer, INFINITE);
    CloseHandle(hTimer);

    // 6. Перевірка стану (WaitForMultipleObjects)
    // Перевіряємо, чи всі 10 процесів перейшли в сигнальний стан
    DWORD waitResult = WaitForMultipleObjects((DWORD)processes.size(), processes.data(), TRUE, 0);

    if (waitResult == WAIT_OBJECT_0) {
        std::cout << "Main: All 10 processes have finished successfully." << std::endl;
    }
    else {
        std::cout << "Main: Some processes are still active or an error occurred." << std::endl;
    }

    // Очищення ресурсів
    for (HANDLE h : processes) CloseHandle(h);
    CloseHandle(hAnonMutex);
    CloseHandle(hSemaphore);
    CloseHandle(hSingleInstance);

    std::cout << "Main process finished." << std::endl;
    system("pause");
    return 0;
}