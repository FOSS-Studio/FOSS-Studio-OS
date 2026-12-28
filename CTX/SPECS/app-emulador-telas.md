# SPEC — Telas do app do emulador

- **Component ID:** FSOS-COMP-001
- **Status:** PARTIALLY_IMPLEMENTED
- **Last verified commit:** 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- **Owner approval:** 24/12, "ótimo, pode fazer o app android"
- **Implementation paths:** `android/app/`

O canvas original é privado do proprietário; este é o registro no repositório.

## Visual (aprovado)

Tema claro, sólido, **levemente** minimalista. Sem "liquid glass", vidro ou gradiente colorido (versões
recusadas). Referência de simplicidade: apps de emulador como iDroid e LightTouch.

| Uso | Valor |
|---|---|
| Fundo / cartão / borda | `#F5F6F8` / `#FFFFFF` / 1 px `#E5E7EC`, raio 20 |
| Texto / secundário | `#14161A` / `#575D68` |
| Destaque / suave | `#2557D6` / `#EAF0FD` |
| OK | `#14663A` sobre `#E2F4E9` |
| Aviso | `#7A4800` sobre `#FFF1D6` |
| Perigo | `#B42318` sobre `#FDE8E6` |
| Tela do sistema | `#111317` a `#20232A` |

Título 28 sp; seção 17; linha 15 com subtítulo 13. Botão principal 52 dp, raio 16. Progresso em 3 segmentos.

## Telas

| # | Tela | Conteúdo |
|---|---|---|
| 1 | Começar | marca, nome, "Um sistema livre dentro do seu celular. Sem root e sem mexer no Android."; três passos; "Começar" e "Já tenho um arquivo .osb" |
| 2 | Checagem (passo 1) | arm64, Android 10+, memória, espaço, com OK ou Pouca; "Liberar segundo plano"; "Continuar" |
| 3 | Obter o sistema (2) | download com porcentagem, Pausar e Cancelar; "Usar um arquivo .osb" ("Abra só arquivos em que você confia.") |
| 4 | Seu aparelho (3) | nome; tela (Este celular, 480×800, 1280×800); desempenho (Automático, Leve); "Criar e ligar" |
| 5 | Ligando | nome e estado; tela escura; etapa do boot; "Ver console", "Cancelar" |
| 6 | Aparelhos | cartões com miniatura da tela, nome, estado, versão e tamanho; Continuar ou Ligar; "Um liga por vez. Cada um guarda os próprios dados."; "Novo aparelho"; ajustes |
| 7 | Rodando | voltar, nome, "Rodando", ajustes; tela grande; Início, Voltar, Energia, Mais |
| 8 | Controles (folha) | Volume −, Volume +, Girar, Teclado, Tela cheia, Capturar; Instalar app (.app); Pausar; Desligar (vermelho) |
| 9 | Ajustes | Internet no sistema (desligada); Continuar em segundo plano; Mostrar desempenho; Atualizar o sistema; Compartilhar registros; Sobre e licenças; Apagar este aparelho |
| 10 | Erro | "O sistema parou sozinho"; explicação e "Seus dados não foram apagados."; fim do console; "Ligar de novo", "Compartilhar registro" |

## Diferenças da implementação

As funções que faltam estão em `docs/apk.md`. Também diferem: a tela 3 só importa
arquivo; a tela 5 tem 3 etapas; tocar no contador de quadros abre o console (0129); a tela 6 não mostra miniatura nem versão; o desempenho mostra só quadros por
segundo e tempo.

Aparência e as diferenças acima: aprovado pelo proprietário em 27/12 ("tá ok"), depois de usar o app no aparelho. As funções que faltam continuam
faltando.
