// ST_pr13.cpp : Этот файл содержит функцию "main". Здесь начинается и заканчивается выполнение программы.
//

#include <iostream>
#include <Windows.h>
#include <conio.h>
#include <string>
using  namespace std ;
CRITICAL_SECTION cs;

HANDLE eventPlayerAttack; // чтобы все игроки проснулись одновременно-ручной
HANDLE eventMassAttack; // Кратковременно сигнализирует всем ожидающим. Событие сигнальное пока сами не сбросим его
HANDLE eventGameOver; // Достаточно одного сигнала, а дальше флаги
bool gameOver = false;
bool win = false;

struct Bayum {
    long health = 9000000;
    int resist = 44;
    int damage = 73843;
    int specialDamage = 150000;
    int attackCooldown = 2;
    int specialCooldown = 10;
};

struct Player {
    long health = 500000;
    int damage = 12000;
    int specialDamage = 30000;
    int attackCooldown = 2;
    int specialCooldown = 5;
    int defense = 20;
    int dodgeChance = 15;
    char name[64];
};

Bayum boss;
Player* players = nullptr;
int playerCount = 0;
int alivePlayers = 0;
long long* playerDamage = nullptr;

//поток спецудара игрока
DWORD WINAPI SpecialTimerThread(LPVOID param) {
    int index = *(int*)param;
    delete (int*)param;

    HANDLE eventSpecial = CreateEvent(NULL, FALSE, FALSE, NULL);

    //для спецудара
    while (!gameOver && players[index].health > 0) {
        Sleep(players[index].specialCooldown * 1000);

        if (gameOver || players[index].health <= 0) break;

        SetEvent(eventSpecial);

        WaitForSingleObject(eventSpecial, INFINITE);
    }

    CloseHandle(eventSpecial);
    return 0;
}

DWORD WINAPI PlayerThread(LPVOID param) {
    int index = *(int*)param;
    delete (int*)param;

    HANDLE specialEvent = CreateEvent(NULL, FALSE, FALSE, NULL);// спец атака с ручным

    int* timer = new int(index);
    HANDLE timerThread = CreateThread(NULL, 0, SpecialTimerThread, timer, 0, NULL);

    while (!gameOver && players[index].health > 0) {
        HANDLE waitHandles[2] = { eventPlayerAttack, eventMassAttack };
        DWORD waitResult = WaitForMultipleObjects(2, waitHandles, FALSE, INFINITE);

        //массовая атака ход пропускается
        if (waitResult == WAIT_OBJECT_0 + 1) {
            continue;
        }

        if (gameOver || players[index].health <= 0) break;

        EnterCriticalSection(&cs);

        if (boss.health <= 0) {
            gameOver = true;
            win = true;
            SetEvent(eventGameOver);
            LeaveCriticalSection(&cs);
            break;
        }

       /* DWORD waitResult2 = WaitForSingleObject(specialEvent, 0);

        int damage;

        if (waitResult2 == WAIT_OBJECT_0) {
            damage = players[index].specialDamage * (100 - boss.resist) / 100;
            cout << "\033[33mИгрок " << index + 1 << " использует спецудар, урон= \033[0m" << damage << endl;
            ResetEvent(specialEvent);
        }
        else {
            damage = players[index].damage * (100 - boss.resist) / 100;
            cout << "\033[35mИгрок " << index + 1 << " нанес урон= " << damage <<"\033[0m";
        }

        boss.health -= damage;
        playerDamage[index] += damage;

        cout << "\033[35mЗдоровье босса= " << boss.health <<"\033[0m"<< endl;*/

        // Вычисляем урон ДО входа в КС
        DWORD waitResult2 = WaitForSingleObject(specialEvent, 0);
        int damage;
        bool isSpecial = (waitResult2 == WAIT_OBJECT_0);

        if (isSpecial) {
            damage = players[index].specialDamage * (100 - boss.resist) / 100;
        }
        else {
            damage = players[index].damage * (100 - boss.resist) / 100;
        }

        //входим в КС только для применения урона
        EnterCriticalSection(&cs);

        if (boss.health <= 0) {
            gameOver = true;
            win = true;
            SetEvent(eventGameOver);
            LeaveCriticalSection(&cs);
            break;
        }

        boss.health -= damage;
        playerDamage[index] += damage;
        long long bossHealthNow = boss.health;  // Копируем для вывода вне КС

        LeaveCriticalSection(&cs);

        //Вывод — вне критической секции (не блокирует другие потоки)
        if (isSpecial) {
            cout << "\033[33mИгрок " << index + 1 << " использует спецудар, урон= \033[0m" << damage << endl;
        }
        else {
            cout << "\033[35mИгрок " << index + 1 << " нанес урон= " << damage << "\033[0m";
        }
        cout << "\033[35mЗдоровье босса= " << bossHealthNow << "\033[0m" << endl;

        if (boss.health <= 0) {
            cout << "\033[31mБосс умер\033[0m" << endl;
            gameOver = true;
            win = true;
            SetEvent(eventGameOver);
        }

        LeaveCriticalSection(&cs);

        Sleep(100);
    }

    if (players[index].health <= 0) {
        EnterCriticalSection(&cs);
        alivePlayers--;
        cout << "\033[31mИгрок\033[0m " << index + 1 << "\033[31m погиб\033[0m" << endl;
        LeaveCriticalSection(&cs);
    }

    CloseHandle(timerThread);
    CloseHandle(specialEvent);
    return 0;
}

DWORD WINAPI BossThread(LPVOID param) {
    //запоминает время атак последних
    int lastAttack = GetTickCount();
    int lastSpecial = GetTickCount();

    while (!gameOver && boss.health > 0) {
        int current = GetTickCount();

        EnterCriticalSection(&cs);

        if (alivePlayers <= 0) {
            gameOver = true;
            SetEvent(eventGameOver);
            LeaveCriticalSection(&cs);
            break;
        }
        //время проверка
        if (current - lastAttack >= boss.attackCooldown * 1000) {
            int alive[10];
            int aliveIndex = 0;
            for (int i = 0; i < playerCount; i++) {
                if (players[i].health > 0) {
                    alive[aliveIndex++] = i;
                }
            }

            if (aliveIndex > 0) {
                int target = alive[rand() % aliveIndex];

                if (rand() % 100 >= players[target].dodgeChance) {
                    int damage = boss.damage * (100 - players[target].defense) / 100;
                    players[target].health -= damage;
                    if (players[target].health <= 0) {
                        alivePlayers--;
                        cout << "Босс нанес игроку" << " урона= " << damage << "Игрок " << target + 1 << " умер" << endl;
                    }
                    else {
                        cout << "\033[33m\nБосс нанес игроку" << " урона= " << damage << "Здоровье игрока " << target + 1 << "= " << players[target].health << endl;
                    }
                }
                else {
                    cout << "\033[32mИгрок " << target + 1 << " уклонился от атаки босса\033[0m" << endl;
                }
            }

            lastAttack = current;

            //SetEvent(eventPlayerAttack);
            SetEvent(eventPlayerAttack);   // Все игроки видят сигнал
            Sleep(10);                      // Даём время всем потокам проснуться
            ResetEvent(eventPlayerAttack); // Сбрасываем событие вручную
        }

        if (current - lastSpecial >= boss.specialCooldown * 1000) {
            float p = 100;
            if (alivePlayers > 1) {
                p = 100 - (5 * (alivePlayers - 1));
            }
            int damage = (boss.specialDamage * p) / 100;

            cout << "\033[31mБосс использовал массовую атаку\033[0m" << endl;

            for (int i = 0; i < playerCount; i++) {
                if (players[i].health > 0) {
                    players[i].health -= damage;

                    if (players[i].health <= 0) {
                        alivePlayers--;
                        cout << "Игрок " << i + 1 << " погиб" << endl;
                    }
                    else {
                        cout << "\033[36mИгрок " << i + 1 << " получил " << damage << " урона. здоровье: \033[0m" << players[i].health <<"\033[0m"<< endl;
                    }
                }
            }

            lastSpecial = current;

            PulseEvent(eventMassAttack); // Которые ждут получают сигнал, остальные нет
        }

        LeaveCriticalSection(&cs);

        Sleep(50);
    }

    return 0;
}

int main() {
    setlocale(LC_ALL, "rus");
    srand(time(NULL));

    cout << "Введите количество игроков (1-10): ";
    cin >> playerCount;

    if (playerCount < 1 || playerCount > 10) {
        cout << "От 1 до 10" << endl;
        return 1;
    }

    InitializeCriticalSection(&cs);

    eventPlayerAttack = CreateEvent(NULL, TRUE, FALSE, NULL);
    eventMassAttack = CreateEvent(NULL, TRUE, FALSE, NULL);
    eventGameOver = CreateEvent(NULL, FALSE, FALSE, NULL);

    players = new Player[playerCount];
    playerDamage = new long long[playerCount]();
    alivePlayers = playerCount;

    for (int i = 0; i < playerCount; i++) {
        string name = "Игрок " + to_string(i + 1);
        strcpy_s(players[i].name, name.c_str());
    }

    HANDLE* playerThreads = new HANDLE[playerCount];

    for (int i = 0; i < playerCount; i++) {
        int* index = new int(i);
        playerThreads[i] = CreateThread(NULL, 0, PlayerThread, index, 0, NULL);
    }

    HANDLE hBossThread = CreateThread(NULL, 0, BossThread, NULL, 0, NULL);

    WaitForSingleObject(eventGameOver, INFINITE);

    if (win) {
        cout << "Вы победили" << endl;
    }
    else {
        cout << "Вы проиграли" << endl;
    }

    WaitForMultipleObjects(playerCount, playerThreads, TRUE, 5000);
    WaitForSingleObject(hBossThread, 5000);

    cout << "\033[33m\nТоп-3\033[0m" << endl;

    int* indices = new int[playerCount];
    for (int i = 0; i < playerCount; i++) indices[i] = i;

    for (int i = 0; i < playerCount - 1; i++) {
        for (int j = 0; j < playerCount - i - 1; j++) {
            if (playerDamage[indices[j]] < playerDamage[indices[j + 1]]) {
                int temp = indices[j];
                indices[j] = indices[j + 1];
                indices[j + 1] = temp;
            }
        }
    }

    int topCount = (playerCount < 3) ? playerCount : 3;
    for (int i = 0; i < topCount; i++) {
        cout << i + 1 << ". " << players[indices[i]].name << " - " << playerDamage[indices[i]] << " урона" << endl;
    }

   /* cout << "\nвсе игроки" << endl;
    for (int i = 0; i < playerCount; i++) {
        cout << players[i].name << " - " << playerDamage[i] << " урона";
        if (players[i].health <= 0) cout << " (умер)";
        cout << endl;
    }*/

    DeleteCriticalSection(&cs);
    CloseHandle(eventPlayerAttack);
    CloseHandle(eventMassAttack);
    CloseHandle(eventGameOver);
    CloseHandle(hBossThread);
    for (int i = 0; i < playerCount; i++) {
        CloseHandle(playerThreads[i]);
    }

    delete[] players;
    delete[] playerThreads;
    delete[] playerDamage;
    delete[] indices;

    return 0;
}