#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAX_LINHA 256
#define MAX_ID 32

typedef struct {
    char id[MAX_ID];
    double ganho;
    double desvio;
    double temp_min;
    double temp_max;
} Sensor;

typedef struct {
    int sensor_idx;
    int instante;
    int valor;
    double temp;
} Leitura;

void limpar_newline(char *str) {
    str[strcspn(str, "\r\n")] = '\0';
}

int ler_inteiro(const char *str, int *destino) {
    if (str == NULL || *str == '\0') return 0;
    for (int i = 0; str[i]; i++) {
        if (str[i] == ' ' || str[i] == '\t') return 0;
    }
    char *endptr;
    long val = strtol(str, &endptr, 10);
    if (*endptr != '\0') return 0;
    *destino = (int)val;
    return 1;
}

int ler_double(const char *str, double *destino) {
    if (str == NULL || *str == '\0') return 0;
    for (int i = 0; str[i]; i++) {
        if (str[i] == ' ' || str[i] == '\t') return 0;
    }
    char *endptr;
    double val = strtod(str, &endptr);
    if (*endptr != '\0') return 0;
    *destino = val;
    return 1;
}

// Divide a linha por vírgulas garantindo exatamente num_esperado campos
int dividir_csv(char *linha, char **campos, int num_esperado) {
    int count = 0;
    char *inicio = linha;
    for (char *p = linha; ; p++) {
        if (*p == ',' || *p == '\0') {
            if (count >= num_esperado) return 0;
            campos[count++] = inicio;
            if (*p == '\0') break;
            *p = '\0';
            inicio = p + 1;
        }
    }
    return (count == num_esperado);
}

int procurar_sensor(const char *id, const Sensor *sensores, int num_sensores) {
    for (int i = 0; i < num_sensores; i++) {
        if (strcmp(sensores[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

double converter_temperatura(Sensor s, int valor) {
    return s.ganho * valor / 1023.0 + s.desvio;
}

int validar_gama(Sensor s, double temp) {
    return (temp >= s.temp_min && temp <= s.temp_max);
}

// Passo 1 (v9-1): carregar qualquer número de sensores de sensores.csv
Sensor *carregar_sensores(const char *ficheiro, int *num_sensores) {
    FILE *fp = fopen(ficheiro, "r");
    if (!fp) {
        fprintf(stderr, "Erro: ficheiro %s nao existe.\n", ficheiro);
        return NULL;
    }

    char linha[MAX_LINHA];
    if (!fgets(linha, sizeof(linha), fp)) {
        fprintf(stderr, "Erro: ficheiro %s vazio.\n", ficheiro);
        fclose(fp);
        return NULL;
    }
    limpar_newline(linha);
    if (strcmp(linha, "Nome,ganho,desvio,tMin,tMax") != 0) {
        fprintf(stderr, "Erro: cabecalho invalido em %s.\n", ficheiro);
        fclose(fp);
        return NULL;
    }

    Sensor *sensores = NULL;
    int capacidade = 0;
    *num_sensores = 0;

    while (fgets(linha, sizeof(linha), fp)) {
        limpar_newline(linha);
        if (strlen(linha) == 0) {
            fprintf(stderr, "Aviso: linha mal formatada em %s.\n", ficheiro);
            continue;
        }

        char copia[MAX_LINHA];
        strncpy(copia, linha, MAX_LINHA);
        copia[MAX_LINHA - 1] = '\0';

        char *campos[5];
        double ganho, desvio, tMin, tMax;

        if (!dividir_csv(copia, campos, 5) ||
            strlen(campos[0]) == 0 || strlen(campos[0]) >= MAX_ID ||
            !ler_double(campos[1], &ganho) ||
            !ler_double(campos[2], &desvio) ||
            !ler_double(campos[3], &tMin) ||
            !ler_double(campos[4], &tMax)) {
            fprintf(stderr, "Aviso: linha mal formatada em %s.\n", ficheiro);
            continue;
        }

        if (*num_sensores == capacidade) {
            int nova_cap = (capacidade == 0) ? 8 : capacidade * 2;
            Sensor *temp = realloc(sensores, nova_cap * sizeof(Sensor));
            if (!temp) {
                fprintf(stderr, "Erro: falta de memoria ao ler sensores.\n");
                free(sensores);
                fclose(fp);
                return NULL;
            }
            sensores = temp;
            capacidade = nova_cap;
        }

        strcpy(sensores[*num_sensores].id, campos[0]);
        sensores[*num_sensores].ganho = ganho;
        sensores[*num_sensores].desvio = desvio;
        sensores[*num_sensores].temp_min = tMin;
        sensores[*num_sensores].temp_max = tMax;
        (*num_sensores)++;
    }

    fclose(fp);

    if (*num_sensores == 0) {
        fprintf(stderr, "Erro: ficheiro %s sem dados validos.\n", ficheiro);
        free(sensores);
        return NULL;
    }

    // Ajustar ao tamanho exato lido (memória proporcional)
    Sensor *exato = realloc(sensores, (*num_sensores) * sizeof(Sensor));
    return exato ? exato : sensores;
}

// Devolve: -1 se Sensor desconhecido, 0 se Linha inválida, 1 se válida
int parse_linha(const char *linha, const Sensor *sensores, int num_sensores,
                int *sensor_idx, int *instante, int *valor) {
    const char *virgula = strchr(linha, ',');
    if (virgula == NULL) {
        return 0; // Sem vírgulas -> Linha inválida
    }

    size_t len_id = (size_t)(virgula - linha);
    if (len_id == 0 || len_id >= MAX_ID) {
        return -1; // Sensor desconhecido
    }

    char id[MAX_ID];
    strncpy(id, linha, len_id);
    id[len_id] = '\0';

    int idx = procurar_sensor(id, sensores, num_sensores);
    if (idx == -1) {
        return -1; // Sensor verificado antes da estrutura da linha
    }

    char copia[MAX_LINHA];
    strncpy(copia, linha, MAX_LINHA);
    copia[MAX_LINHA - 1] = '\0';

    char *campos[3];
    if (!dividir_csv(copia, campos, 3) ||
        !ler_inteiro(campos[1], instante) ||
        !ler_inteiro(campos[2], valor)) {
        return 0; // Linha inválida
    }

    *sensor_idx = idx;
    return 1;
}

// Passo 2 (v9-2): ler ficheiro de dados numa única passagem
int processar_ficheiro(FILE *fp, const Sensor *sensores, int num_sensores,
                       Leitura **leituras, int *total_leituras, int *capacidade) {
    char linha[MAX_LINHA];

    while (fgets(linha, sizeof(linha), fp) != NULL) {
        limpar_newline(linha);

        if (strcmp(linha, "FIM") == 0) {
            break;
        }

        int sensor_idx, instante, valor;
        int estado = parse_linha(linha, sensores, num_sensores, &sensor_idx, &instante, &valor);

        if (estado == -1) {
            printf("Sensor desconhecido\n");
            continue;
        }
        if (estado == 0) {
            printf("Linha inválida\n");
            continue;
        }

        double temp = converter_temperatura(sensores[sensor_idx], valor);
        if (!validar_gama(sensores[sensor_idx], temp)) {
            printf("Valor fora da gama\n");
            continue;
        }

        if (*total_leituras == *capacidade) {
            int nova_cap = (*capacidade == 0) ? 16 : (*capacidade) * 2;
            Leitura *novo = realloc(*leituras, nova_cap * sizeof(Leitura));
            if (!novo) {
                fprintf(stderr, "Aviso: falta de memoria ao guardar leituras.\n");
                return -1;
            }
            *leituras = novo;
            *capacidade = nova_cap;
        }

        printf("[%s]: %.2f (t=%d)\n", sensores[sensor_idx].id, temp, instante);

        (*leituras)[*total_leituras].sensor_idx = sensor_idx;
        (*leituras)[*total_leituras].instante = instante;
        (*leituras)[*total_leituras].valor = valor;
        (*leituras)[*total_leituras].temp = temp;
        (*total_leituras)++;
    }

    return 1;
}

void imprimir_leituras(const Leitura *leituras, int total, const Sensor *sensores) {
    printf("\nLeituras registadas (sensor instante: valor -> temperatura):\n");
    for (int i = 0; i < total; i++) {
        int s = leituras[i].sensor_idx;
        printf("%s %d: %3d -> %6.2f\n",
               sensores[s].id,
               leituras[i].instante,
               leituras[i].valor,
               leituras[i].temp);
    }
}

void imprimir_estatisticas(const Leitura *leituras, int total, const Sensor *sensores, int num_sensores) {
    for (int s = 0; s < num_sensores; s++) {
        int contagem = 0;
        double min = 0.0, max = 0.0, soma = 0.0;

        for (int i = 0; i < total; i++) {
            if (leituras[i].sensor_idx == s) {
                double t = leituras[i].temp;
                if (contagem == 0) {
                    min = max = t;
                } else {
                    if (t < min) min = t;
                    if (t > max) max = t;
                }
                soma += t;
                contagem++;
            }
        }

        if (contagem > 0) {
            double media = soma / contagem;
            double soma_quad = 0.0;

            for (int i = 0; i < total; i++) {
                if (leituras[i].sensor_idx == s) {
                    double diferenca = leituras[i].temp - media;
                    soma_quad += diferenca * diferenca;
                }
            }

            double desvio_padrao = (contagem > 1) ? sqrt(soma_quad / (contagem - 1)) : 0.0;

            printf("\nSensor %s\n", sensores[s].id);
            printf("Número de valores lidos: %d\n", contagem);
            printf("Temperatura mínima: %8.2f\n", min);
            printf("Temperatura máxima: %8.2f\n", max);
            printf("Temperatura média:  %8.2f\n", media);
            printf("Desvio-padrão:      %8.2f\n", desvio_padrao);
        }
    }
}

int main(int argc, char *argv[]) {
    int num_sensores = 0;
    Sensor *sensores = carregar_sensores("sensores.csv", &num_sensores);
    if (!sensores) {
        return 1;
    }

    Leitura *leituras = NULL;
    int total_leituras = 0;
    int capacidade = 0;
    int ficheiros_validos = 0;

    // Requisitos adicionais (v9-3): vários ficheiros na linha de comandos
    if (argc > 1) {
        for (int i = 1; i < argc; i++) {
            FILE *fp = fopen(argv[i], "r");
            if (!fp) {
                fprintf(stderr, "Aviso: ficheiro %s nao existe.\n", argv[i]);
                continue;
            }

            char linha[MAX_LINHA];
            if (!fgets(linha, sizeof(linha), fp)) {
                fprintf(stderr, "Aviso: cabecalho invalido em %s.\n", argv[i]);
                fclose(fp);
                continue;
            }
            limpar_newline(linha);
            if (strcmp(linha, "sensor,instante,valor") != 0) {
                fprintf(stderr, "Aviso: cabecalho invalido em %s.\n", argv[i]);
                fclose(fp);
                continue;
            }

            ficheiros_validos++;
            int estado = processar_ficheiro(fp, sensores, num_sensores,
                                            &leituras, &total_leituras, &capacidade);
            fclose(fp);

            if (estado == -1) {
                break; // Falta de memória: mostra relatório com o que já registou
            }
        }
    }

    // Se nenhum ficheiro válido foi indicado na linha de comandos, pede ao utilizador
    if (argc == 1 || ficheiros_validos == 0) {
        char nome_ficheiro[MAX_LINHA];
        FILE *fp = NULL;

        while (1) {
            printf("Nome do ficheiro de dados: ");
            if (!fgets(nome_ficheiro, sizeof(nome_ficheiro), stdin)) {
                free(leituras);
                free(sensores);
                return 1;
            }
            limpar_newline(nome_ficheiro);

            fp = fopen(nome_ficheiro, "r");
            if (fp) break;

            printf("Ficheiro não encontrado\n");
        }

        char linha[MAX_LINHA];
        if (!fgets(linha, sizeof(linha), fp)) {
            fprintf(stderr, "Erro: cabecalho invalido em %s.\n", nome_ficheiro);
            fclose(fp);
            free(leituras);
            free(sensores);
            return 1;
        }
        limpar_newline(linha);
        if (strcmp(linha, "sensor,instante,valor") != 0) {
            fprintf(stderr, "Erro: cabecalho invalido em %s.\n", nome_ficheiro);
            fclose(fp);
            free(leituras);
            free(sensores);
            return 1;
        }

        processar_ficheiro(fp, sensores, num_sensores, &leituras, &total_leituras, &capacidade);
        fclose(fp);
    }

    // Ajusta a memória das leituras ao tamanho exato (memória proporcional)
    if (total_leituras > 0) {
        Leitura *exato = realloc(leituras, total_leituras * sizeof(Leitura));
        if (exato) leituras = exato;
    }

    imprimir_leituras(leituras, total_leituras, sensores);
    imprimir_estatisticas(leituras, total_leituras, sensores, num_sensores);

    free(leituras);
    free(sensores);

    return 0;
}
