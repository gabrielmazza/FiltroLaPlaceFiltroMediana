#ifndef FILTRO_MEDIANA_H
#define FILTRO_MEDIANA_H

#include "../include/bmp_io.h"

void aplicarFiltroMediana(unsigned char* dataOriginal, BITMAPINFOHEADER infoHeader, int tamanhoMascara, int num_execucoes, int usar_threads);
void aplicarFiltroMedianaThreads(unsigned char* dataOriginal, BITMAPINFOHEADER infoHeader, int tamanhoMascara, int num_threads);
void aplicarFiltroMedianaProcessos(unsigned char* dataOriginal, BITMAPINFOHEADER infoHeader, int tamanhoMascara, int num_processos);


#endif
