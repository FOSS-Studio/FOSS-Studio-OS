// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Aleatoriedade do sistema e leitura de senha. Nada aqui tem valor de reserva:
// se o sistema falhar, a funcao falha.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Enche buf com n bytes de getrandom(). false em qualquer falha (nunca
// devolve bytes parciais como sucesso).
bool random_bytes(uint8_t* buf, size_t n);

enum class PassError : uint8_t {
    Ok = 0,
    ReadFailed,   // erro de leitura
    Empty,        // linha vazia ou fim da entrada sem nenhum byte
    TooLong,      // maior que o buffer
    NoTerminal,   // /dev/tty indisponivel ou sem controle de eco
    Interrupted,  // Ctrl+C / SIGTERM / SIGHUP durante a digitacao
};

// Le uma linha de um descritor (so o '\n' final e removido). Nao mexe em
// mais nada do descritor: le byte a byte. Em falha buf e *n ficam zerados.
PassError read_password_fd(int fd, uint8_t* buf, size_t cap, size_t* n);

// Le uma linha de /dev/tty sem eco, imprimindo prompt antes. Restaura o
// terminal e os sinais mesmo se interrompida. Em falha buf e *n ficam zerados.
PassError read_password_tty(const char* prompt, uint8_t* buf, size_t cap, size_t* n);
