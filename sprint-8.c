#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <limits.h>
#include <errno.h>

#define VERSAO 1
#define MAX_SENSORES 10
#define MAX_LEITURAS 20
#define TAM 256

struct Sensor
{
    char nome[32];
    double ganho, desvio, tMin, tMax;
};

struct Leitura
{
    int sensor, instante, valor;
    double temperatura;
};

// Ler uma linha

int lerLinha(FILE *f, char linha[])
{
    if (fgets(linha, TAM, f) == NULL)
        return 0;

    if (strchr(linha, '\n') == NULL)
    {
        int c = fgetc(f);

        if (c != '\n' && c != EOF)
        {
            while ((c = fgetc(f)) != '\n' && c != EOF) { }
            return -1;
        }
    }

    linha[strcspn(linha, "\r\n")] = '\0';

    return 1;
}

// Ler a configuracao dos sensores

int lerSensores(struct Sensor sensores[])
{
    FILE *f = fopen("sensores.csv", "r");
    char linha[TAM], extra;
    int n = 0, estado;

    if (f == NULL)
    {
        fprintf(stderr, "Aviso: sensores.csv nao encontrado\n");
        return 0;
    }

    estado = lerLinha(f, linha);

    if (estado == 0)
        fprintf(stderr, "Aviso: ficheiro sem sensores\n");

    else if (estado != 1 || strcmp(linha, "Nome,ganho,desvio,tMin,tMax") != 0)
        fprintf(stderr, "Erro: cabecalho incorreto\n");

    else
    {
        while (n < MAX_SENSORES && (estado = lerLinha(f, linha)) != 0)
        {
            struct Sensor s;

            if (estado == 1 &&
                sscanf(linha, "%31[^, \t],%lf,%lf,%lf,%lf %c",
                       s.nome, &s.ganho, &s.desvio,
                       &s.tMin, &s.tMax, &extra) == 5 &&
                isfinite(s.ganho) && isfinite(s.desvio) &&
                isfinite(s.tMin) && isfinite(s.tMax))
                sensores[n++] = s;

            else
                fprintf(stderr, "Aviso: linha de configuracao invalida\n");
        }

        if (n == 0)
            fprintf(stderr, "Aviso: ficheiro sem sensores\n");
    }

    fclose(f);

    return n;
}

// Procurar um sensor

int procurarSensor(struct Sensor sensores[], int n, char nome[])
{
    for (int i = 0; i < n; i++)
        if (strcmp(sensores[i].nome, nome) == 0)
            return i;

    return -1;
}

// Validar numeros inteiros

int lerInteiro(char texto[], int *valor)
{
    char *fim;
    errno = 0;

    long x = strtol(texto, &fim, 10);

    if (fim == texto || *fim != '\0' || errno == ERANGE ||
        x < INT_MIN || x > INT_MAX)
        return 0;

    *valor = (int)x;

    return 1;
}

// Converter o valor em temperatura

double converter(struct Sensor s, int valor)
{
    return s.ganho * valor / 1023.0 + s.desvio;
}

// Ler os dados

int lerLeituras(FILE *f, struct Sensor sensores[], int ns,
                struct Leitura leituras[])
{
    char linha[TAM], nome[TAM], a[TAM], b[TAM], extra;
    int n = 0, total = 0, estado;

    while (total < MAX_LEITURAS && (estado = lerLinha(f, linha)) != 0)
    {
        if (estado == 1 && strcmp(linha, "FIM") == 0)
            break;

        int campos, instante, valor;

        if (VERSAO == 1)
            campos = sscanf(linha, "%255s %255s %255s %c",
                            nome, a, b, &extra);
        else
            campos = sscanf(linha, "%255[^,],%255[^,],%255[^,]%c",
                            nome, a, b, &extra);

        if (campos < 1)
        {
            printf("Linha inválida\n");
            continue;
        }

        int s = procurarSensor(sensores, ns, nome);

        if (s == -1)
        {
            printf("Sensor desconhecido\n");
            continue;
        }

        if (estado != 1 || campos != 3 ||
            !lerInteiro(a, &instante) || !lerInteiro(b, &valor))
        {
            printf("Linha inválida\n");
            continue;
        }

        total++;

        double t = converter(sensores[s], valor);

        if (t < sensores[s].tMin || t > sensores[s].tMax)
        {
            printf("Valor fora da gama\n");
            continue;
        }

        if (VERSAO == 1)
            printf("%.2f\n", t);
        else
            printf("[%s]: %.2f (t=%d)\n", nome, t, instante);

        leituras[n].sensor = s;
        leituras[n].instante = instante;
        leituras[n].valor = valor;
        leituras[n].temperatura = t;

        n++;
    }

    return n;
}

// Apresentar as leituras e as estatisticas

void relatorio(struct Sensor sensores[], int ns,
               struct Leitura l[], int n)
{
    printf("\nLeituras registadas (sensor instante: valor -> temperatura):\n");

    for (int i = 0; i < n; i++)
        printf("%s %d: %d -> %6.2f\n",
               sensores[l[i].sensor].nome,
               l[i].instante, l[i].valor, l[i].temperatura);

    for (int s = 0; s < ns; s++)
    {
        double t[MAX_LEITURAS], soma = 0, dp = 0;
        int k = 0;

        for (int i = 0; i < n; i++)
            if (l[i].sensor == s)
                t[k++] = l[i].temperatura;

        if (k == 0)
            continue;

        double min = t[0], max = t[0];

        for (int i = 0; i < k; i++)
        {
            if (t[i] < min)
                min = t[i];

            if (t[i] > max)
                max = t[i];

            soma += t[i];
        }

        double media = soma / k;

        for (int i = 0; i < k; i++)
            dp += (t[i] - media) * (t[i] - media);

        printf("\nSensor %s\n", sensores[s].nome);
        printf("Número de valores lidos: %d\n", k);
        printf("Temperatura mínima:    %6.2f\n", min);
        printf("Temperatura máxima:    %6.2f\n", max);
        printf("Temperatura média:     %6.2f\n", media);
        printf("Desvio-padrão:         %6.2f\n", sqrt(dp / k));
    }
}

// Funcao principal

int main(int argc, char *argv[])
{
    struct Sensor sensores[MAX_SENSORES];
    struct Leitura leituras[MAX_LEITURAS];
    char linha[TAM];

    int ns = lerSensores(sensores);

    if (ns == 0)
        return 1;

    FILE *f = stdin;

    // Passos 2 e 3

    if (VERSAO >= 2)
    {
        f = NULL;

        if (VERSAO == 3 && argc > 1)
            f = fopen(argv[1], "r");

        while (f == NULL)
        {
            printf("Nome do ficheiro de dados: ");
            fflush(stdout);

            int estado = lerLinha(stdin, linha);

            if (estado == 0)
                return 1;

            if (estado == 1)
                f = fopen(linha, "r");

            if (f == NULL)
                printf("Ficheiro não encontrado\n");
        }

        if (lerLinha(f, linha) != 1 ||
            strcmp(linha, "sensor,instante,valor") != 0)
        {
            fprintf(stderr, "Erro: cabecalho incorreto no ficheiro de dados\n");

            fclose(f);
            return 1;
        }
    }

    int n = lerLeituras(f, sensores, ns, leituras);

    if (f != stdin)
        fclose(f);

    relatorio(sensores, ns, leituras, n);

    return 0;
}
