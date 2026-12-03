#include <windows.h>
#include <iostream>
#include <vector>
#include <string>

// Functie simpla care verifica daca un numar este prim
bool estePrim(int n) {
    if (n < 2) return false;
    for (int d = 2; d * d <= n; d++) {
        if (n % d == 0) return false;
    }
    return true;
}

int main(int argc, char* argv[]) {
    // =========================================================================
    // 1. LOGICA PENTRU PROCESUL COPIL (pornit cu argumentul "child")
    // =========================================================================
    if (argc == 2 && std::string(argv[1]) == "child") {
        // Preluam capetele pipe-urilor redirectate catre stdin si stdout
        HANDLE hPipeIn = GetStdHandle(STD_INPUT_HANDLE);
        HANDLE hPipeOut = GetStdHandle(STD_OUTPUT_HANDLE);

        int interval[2];
        DWORD bytesRead;

        // Citim intervalul [start, end] trimis de procesul parinte
        if (ReadFile(hPipeIn, interval, sizeof(interval), &bytesRead, NULL) && bytesRead == sizeof(interval)) {
            int start = interval[0];
            int end = interval[1];

            // Cautam numerele prime si le trimitem inapoi prin pipe-ul de iesire
            for (int num = start; num <= end; num++) {
                if (estePrim(num)) {
                    DWORD bytesWritten;
                    WriteFile(hPipeOut, &num, sizeof(num), &bytesWritten, NULL);
                }
            }
        }
        return 0;
    }

    // =========================================================================
    // 2. LOGICA PENTRU PROCESUL PARINTE (programul initial)
    // =========================================================================
    const int NR_PROCESE = 10;
    char caleExe[MAX_PATH];
    GetModuleFileNameA(NULL, caleExe, MAX_PATH);

    // Atribute de securitate necesare pentru ca procesele copil sa poata mosteni pipe-urile
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = NULL;

    HANDLE hProcese[NR_PROCESE];
    HANDLE hCitireDeLaCopil[NR_PROCESE];

    for (int i = 0; i < NR_PROCESE; i++) {
        HANDLE hParinteScrie, hCopilCiteste; // Pipe 1: Parinte -> Copil (intervalul)
        HANDLE hCopilScrie, hParinteCiteste; // Pipe 2: Copil -> Parinte (numerele prime)

        // Cream cele doua pipe-uri
        if (!CreatePipe(&hCopilCiteste, &hParinteScrie, &sa, 0) ||
            !CreatePipe(&hParinteCiteste, &hCopilScrie, &sa, 0)) {
            std::cerr << "Eroare la crearea pipe-urilor!\n";
            return 1;
        }

        // Ne asiguram ca capetele pastrate de parinte NU sunt mostenite de copil
        SetHandleInformation(hParinteScrie, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(hParinteCiteste, HANDLE_FLAG_INHERIT, 0);

        // Configuram copilul sa foloseasca cele doua pipe-uri ca intrare/iesire standard
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = hCopilCiteste;
        si.hStdOutput = hCopilScrie;
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        ZeroMemory(&pi, sizeof(pi));

        std::string comanda = "\"" + std::string(caleExe) + "\" child";
        std::vector<char> cmdBuffer(comanda.begin(), comanda.end());
        cmdBuffer.push_back('\0');

        // Pornim procesul copil (al 5-lea parametru este TRUE pentru mostenirea pipe-urilor)
        if (!CreateProcessA(NULL, cmdBuffer.data(), NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
            std::cerr << "Eroare la crearea procesului " << i + 1 << "!\n";
            return 1;
        }

        // Parintele inchide capetele care apartin copilului (foarte important pentru evitarea blocajelor)
        CloseHandle(hCopilCiteste);
        CloseHandle(hCopilScrie);
        CloseHandle(pi.hThread);

        // Trimitem intervalul de 1000 de numere catre copil: [1..1000], [1001..2000], etc.
        int interval[2] = { i * 1000 + 1, (i + 1) * 1000 };
        DWORD bytesWritten;
        WriteFile(hParinteScrie, interval, sizeof(interval), &bytesWritten, NULL);

        // Inchidem capatul de scriere dupa ce am trimis intervalul
        CloseHandle(hParinteScrie);

        hProcese[i] = pi.hProcess;
        hCitireDeLaCopil[i] = hParinteCiteste;
    }

    // Citim si afisam numerele prime primite de la fiecare proces copil
    int totalPrime = 0;
    for (int i = 0; i < NR_PROCESE; i++) {
        int start = i * 1000 + 1;
        int end = (i + 1) * 1000;
        std::cout << "Procesul " << i + 1 << " [" << start << " - " << end << "]: ";

        int numarPrim;
        DWORD bytesRead;
        // ReadFile citeste pana cand copilul termina si inchide pipe-ul
        while (ReadFile(hCitireDeLaCopil[i], &numarPrim, sizeof(numarPrim), &bytesRead, NULL) && bytesRead > 0) {
            std::cout << numarPrim << " ";
            totalPrime++;
        }
        std::cout << "\n\n";

        CloseHandle(hCitireDeLaCopil[i]);
    }

    // Asteptam ca toate cele 10 procese sa se inchida complet
    WaitForMultipleObjects(NR_PROCESE, hProcese, TRUE, INFINITE);
    for (int i = 0; i < NR_PROCESE; i++) {
        CloseHandle(hProcese[i]);
    }

    std::cout << "Total numere prime gasite pana la 10 000: " << totalPrime << "\n";
    return 0;
}