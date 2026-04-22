#ifndef FILTRO_LAPLACIANO_H
#define FILTRO_LAPLACIANO_H

#include "bmp_io.h"

void aplicarFiltroLaplaciano(unsigned char* dataOriginal, BITMAPINFOHEADER infoHeader, int tamanhoMascara, int num_execucoes, int usar_threads);
void aplicarFiltroLaplacianoProcessos(unsigned char* dataOriginal, BITMAPINFOHEADER infoHeader, int tamanhoMascara, int num_processos);
void aplicarFiltroLaplacianoThreads(unsigned char* dataOriginal, BITMAPINFOHEADER infoHeader, int tamanhoMascara, int num_threads);

#endif
