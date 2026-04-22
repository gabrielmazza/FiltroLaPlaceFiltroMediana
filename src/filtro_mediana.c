#include <stdlib.h>
#include <unistd.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <string.h>
#include <stdio.h>
#include <pthread.h>

#include "../include/filtro_mediana.h"
#include "../include/bmp_io.h"

// Estrutura para passar dados para cada thread
typedef struct {
    unsigned char* origem;
    unsigned char* destino;
    int width, height;
    int row_padded;
    int tamanhoMascara;
    int id_thread;
    int num_threads;
} ThreadArgs;


// ======================= Funções auxiliares =========================

/**
 * @brief Calcula a mediana dos valores em uma janela de pixels.
 *
 * A função realiza uma ordenação simples dos valores e retorna o valor central.
 */
unsigned char calcularMediana(unsigned char* janela, int tamanho) {
    // Ordenação bubble sort simples (poderia ser otimizado com counting sort) --> se der tempo a gnt implementa
    for (int i = 0; i < tamanho - 1; i++) {
        for (int j = i + 1; j < tamanho; j++) {
            if (janela[i] > janela[j]) {
                unsigned char tmp = janela[i];
                janela[i] = janela[j];
                janela[j] = tmp;
            }
        }
    }
    return janela[tamanho / 2];
}


/**
 * Acessa um pixel na posição (x, y), retornando apenas o canal R.
 * Como a imagem é em tons de cinza, R = G = B.
 * Se a posição for inválida (fora dos limites), retorna 0 (borda preta).
 */
unsigned char acessarPixel(unsigned char* data, int x, int y, int width, int height) {
    if (x < 0 || x >= width || y < 0 || y >= height) {
        return 0;
    }
    int pos = (y * width + x) * 3;
    return data[pos]; // Como está em tons de cinza, B=G=R
}



// ============================================================================
// FUNÇÃO PÚBLICA: escolha entre threads ou processos
// ============================================================================
void aplicarFiltroMediana(unsigned char* dataOriginal, BITMAPINFOHEADER infoHeader, int tamanhoMascara, int num_execucoes, int usar_threads) {
    if (usar_threads)
        aplicarFiltroMedianaThreads(dataOriginal, infoHeader, tamanhoMascara, num_execucoes);
    else
        aplicarFiltroMedianaProcessos(dataOriginal, infoHeader, tamanhoMascara, num_execucoes);
}


// ======================= Threads =========================
void* threadFiltroMediana(void* arg) {
    ThreadArgs* args = (ThreadArgs*)arg;

    int offset = args->tamanhoMascara/2;
    int janela_tam = args->tamanhoMascara * args->tamanhoMascara;

    unsigned char* janela = (unsigned char *)malloc(janela_tam);
    if (!janela) {
        perror("Erro ao alocar janela");
        pthread_exit(NULL);
    }

    // Cada thread processa linhas alternadas da imagem (round-robin)
    // Ex: Se houver 4 threads:
    // - thread 0 faz linhas 0, 4, 8, ...
    // - thread 1 faz linhas 1, 5, 9, ...
    // - thread 2 faz linhas 2, 6, 10, ...
    // - thread 3 faz linhas 3, 7, 11, ...
    for (int i = args->id_thread; i < args->height; i += args->num_threads) {

        // Loop interno: percorre cada coluna da linha atual
        for (int j = 0; j < args->width; j++) {
            int k = 0;

            // Coleta a janela ao redor do pixel (i,j)
            // Ex: se tamanho do filtro for 3x3 (offset = 1), pega os 9 vizinhos
            for (int mi = -offset; mi <= offset; mi++) {
                for (int mj = -offset; mj <= offset; mj++) {
                    //coordenada x e y
                    int y = i + mi;
                    int x = j + mj;

                    //Pega valor do pixel vizinho da imagem de origem, com tratamento de borda
                    janela[k++] = acessarPixel(args->origem, x, y, args->width, args->height);
                }
            }

            // Aplica a mediana
            unsigned char mediana = calcularMediana(janela, janela_tam);
            int pos = (i * args->width + j) * 3;

            // Grava a mediana em R, G e B (tons de cinza)
            args->destino[pos]     = mediana;
            args->destino[pos + 1] = mediana;
            args->destino[pos + 2] = mediana;
        }
    }

    free(janela);
    pthread_exit(NULL);
}


void aplicarFiltroMedianaThreads(unsigned char* dataOriginal, BITMAPINFOHEADER infoHeader, int tamanhoMascara, int num_threads){
    int width = infoHeader.biWidth;
    int height = abs(infoHeader.biHeight);
    int row_padded = width * 3;
    int data_size = row_padded * height;

    // Aloca cópias da imagem para leitura e escrita
    unsigned char* copia = (unsigned char*)malloc(data_size);
    unsigned char* destino = (unsigned char*)malloc(data_size);
    if(!copia || !destino){
        perror("Erro ao alocar memoria");
        exit(1);
    }
    memcpy(copia, dataOriginal, data_size);

    pthread_t threads[num_threads];
    ThreadArgs args[num_threads];

    // Criação das threads
    for (int i = 0; i < num_threads; i++) {
        args[i] = (ThreadArgs){
            .origem = copia,
            .destino = destino,
            .width = width,
            .height = height,
            .row_padded = row_padded,
            .tamanhoMascara = tamanhoMascara,
            .id_thread = i,
            .num_threads = num_threads
        };

        pthread_create(&threads[i], NULL, threadFiltroMediana, &args[i]);
    }

    //espera todas as threads terminarem
    for (int i = 0; i < num_threads; i++) {
        pthread_join(threads[i], NULL);
    }

    // copia resultado p/ imagem original
    memcpy(dataOriginal, destino, data_size);

    free(copia);
    free(destino);
}




// ======================= Processos =========================
/**
 * @brief Aplica o filtro da mediana de forma paralela usando múltiplos processos e memória compartilhada.
 *
 * A função divide a imagem entre vários processos, cada um processando linhas específicas.
 * A imagem é em tons de cinza, então apenas um canal é considerado (R = G = B).
 */
void aplicarFiltroMedianaProcessos(unsigned char* dataOriginal, BITMAPINFOHEADER infoHeader, int tamanhoMascara, int num_processos) {
    int width = infoHeader.biWidth;
    int height = abs(infoHeader.biHeight);

    // int row_padded = (width * 3 + 3) & (~3); // largura da linha com padding de 4 bytes
    int row_padded = width * 3;
    int data_size = row_padded * height;


    // Criação da memória compartilhada para a imagem
    key_t chave = 5678; // chave arbitrária
    int shmid = shmget(chave, data_size, IPC_CREAT | 0600);
    if (shmid < 0) {
        perror("Erro ao criar memória compartilhada");
        exit(1);
    }

    // Mapeia memória compartilhada para o espaço de endereço do processo
    unsigned char* buffer = (unsigned char*)shmat(shmid, NULL, 0);
    if (buffer == (void*)-1) {
        perror("Erro ao mapear memória compartilhada");
        exit(1);
    }

    // Copia a imagem original para a memória compartilhada
    memcpy(buffer, dataOriginal, data_size);


    int offset = tamanhoMascara / 2;
    int janela_tam = tamanhoMascara * tamanhoMascara;

    // Criação dos processos filhos
    int id_seq = 0;
    for (int i = 1; i < num_processos; i++) {
        pid_t pid = fork();
        if (pid == 0) {
            id_seq = i;  // Cada processo filho identifica seu número
            break;
        }
    }


    // Cópia local da imagem (para leitura segura)
    unsigned char* copia = (unsigned char*)malloc(data_size);
    if (!copia) {
        perror("Erro de alocação");
        exit(1);
    }
    memcpy(copia, buffer, data_size);


    // Vetor para armazenar a vizinhança de cada pixel
    unsigned char* janela = (unsigned char*)malloc(janela_tam);
    if (!janela) {
        perror("Erro de alocação da janela");
        exit(1);
    }


    /**
     * Cada processo irá processar linhas alternadas da imagem:
     * processo 0: linha 1, 1+num_processos, ...
     * processo 1: linha 2, 2+num_processos, ...
     */

    // TODO: Remover ou manter isso comentado
    // for (int i = offset + id_seq; i < height - offset; i += num_processos) {
    //     for (int j = offset; j < width - offset; j++) {
    //         int k = 0;

    //         // Monta a janela de vizinhança
    //         for (int mi = -offset; mi <= offset; mi++) {
    //             for (int mj = -offset; mj <= offset; mj++) {
    //                 int y = i + mi;
    //                 int x = j + mj;
    //                 //int pos = y * row_padded + x * 3;
    //                 //janela[k++] = copia[pos];  // R, G e B são iguais em tons de cinza
    //                 janela[k++] = acessarPixel(copia, x, y, width, height);

    //             }
    //         }

    //         // Calcula a mediana da janela
    //         unsigned char mediana = calcularMediana(janela, janela_tam);

    //         // Escreve o valor nos três canais da imagem (tons de cinza)
    //         int pos = i * row_padded + j * 3;
    //         buffer[pos]     = mediana;
    //         buffer[pos + 1] = mediana;
    //         buffer[pos + 2] = mediana;
    //     }
    // }

    for (int i = id_seq; i < height; i += num_processos) {
        for (int j = 0; j < width; j++) {
            int k = 0;

            // Monta a janela
            for (int mi = -offset; mi <= offset; mi++) {
                for (int mj = -offset; mj <= offset; mj++) {
                    int y = i + mi;
                    int x = j + mj;
                    janela[k++] = acessarPixel(copia, x, y, width, height);
                }
            }

            // Calcula a mediana
            unsigned char mediana = calcularMediana(janela, janela_tam);

            // Grava o resultado nos 3 canais
            int pos = (i * width + j) * 3;
            buffer[pos]     = mediana;
            buffer[pos + 1] = mediana;
            buffer[pos + 2] = mediana;
        }
    }



    free(copia);
    free(janela);

    if (id_seq != 0) {
        // Processo filho encerra e libera memória
        shmdt(buffer);
        exit(0);
    } else {
        // Processo pai aguarda todos os filhos
        for (int i = 1; i < num_processos; i++) wait(NULL);

        // Copia os dados processados de volta para a imagem original
        memcpy(dataOriginal, buffer, data_size);

        // Libera a memória compartilhada
        shmdt(buffer);
        shmctl(shmid, IPC_RMID, NULL);
    }

}
