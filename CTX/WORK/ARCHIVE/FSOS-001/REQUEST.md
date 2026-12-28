# FSOS-001 — Continuidade estratégica na CTX

- **Status:** DONE
- **Created:** 2026-12-24
- **Requested by:** proprietário
- **Branch:** main
- **Base commit:** 04ffa1f497102f8aa4c1d43767a837019288f62a

## Escopo

Só `CTX/`. Sem código. Critérios de aceitação: as seções 3 a 9, 11 e 13 do pedido.

## Spec Delta

ADDED: `SESSION.md`, `STATE.md`, `RECOMMENDATIONS.md`, `REVIEWS.md`, regras 10 e 11. MODIFIED: `README.md`
(entrada e mapa de documentos) e templates. REMOVED: a lista de estrutura e o "estado inicial" do `README.md`.

## Aprovações

- **Specification approved:** o pedido abaixo
- **Design approved:** aprovado pelo proprietário em 27/12 ("tá ok")

## Pedido original

> # FOSS-STUDIO OS — EVOLUÇÃO DO SISTEMA CTX
> ## Continuidade de conhecimento, planejamento estratégico e colaboração entre IAs
>
> Precisamos aperfeiçoar a metodologia de desenvolvimento do FOSS-Studio OS.
>
> O repositório possui um diretório `/CTX`, criado para funcionar como memória técnica compartilhada entre diferentes IAs conversacionais.
>
> Sua missão é analisar a CTX atual e desenvolver um mecanismo que preserve não apenas o estado do código e das tarefas, mas também o conhecimento, as descobertas, o planejamento e as recomendações produzidas pelas IAs durante o desenvolvimento.
>
> Não trate isso como uma simples tarefa de documentação. Estamos projetando o método de colaboração que acompanhará o desenvolvimento do FOSS-Studio OS.
>
> ---
>
> # 1. CONTEXTO DE COLABORAÇÃO
>
> Entenda estas condições como requisitos obrigatórios:
>
> - Utilizamos IAs conversacionais tradicionais, não agentes autônomos.
> - [nomes de modelos removidos a pedido do proprietário, 25/12]
> - Cada IA acessa o mesmo repositório GitHub.
> - Somente uma IA trabalha por vez.
> - Eu escolho manualmente qual IA utilizar, sem sequência predeterminada.
> - Posso trocar de IA a qualquer momento, inclusive durante uma implementação.
> - As IAs entregam alterações em arquivos `.patch`, compatíveis com `git am`.
> - Eu aplico e publico os patches no GitHub.
> - As IAs não compartilham suas conversas ou memória interna.
>
> Portanto, o repositório e a CTX são a fonte persistente de conhecimento.
>
> O objetivo é permitir que qualquer IA consiga assumir o projeto, entender o que aconteceu anteriormente, continuar o trabalho e contribuir para o planejamento futuro sem começar do zero.
>
> # 2. O QUE PRECISAMOS PRESERVAR
>
> Existem três dimensões diferentes de conhecimento que não podem ser confundidas.
>
> ## A. Conhecimento técnico
>
> Tudo que sabemos sobre o sistema:
>
> - Arquitetura existente.
> - Componentes e suas responsabilidades.
> - Interfaces e dependências.
> - Implementações existentes.
> - Decisões arquiteturais aprovadas.
> - Restrições técnicas.
> - Comportamentos verificados.
>
> ## B. Continuidade de execução
>
> Informações sobre o trabalho atual:
>
> - O que foi solicitado.
> - O que já foi implementado.
> - Como foi implementado.
> - O que está incompleto.
> - Quais problemas foram encontrados.
> - Quais testes foram executados.
> - Qual é a próxima ação concreta.
>
> ## C. Continuidade estratégica
>
> Esta dimensão é especialmente importante.
>
> Queremos preservar a capacidade das IAs de analisar o projeto e identificar espontaneamente o que deveria ser feito em seguida.
>
> Durante o desenvolvimento, uma IA pode perceber que:
>
> - Um componente ainda está incompleto.
> - Existe uma dependência que precisa ser implementada.
> - Uma funcionalidade deveria ser desenvolvida antes de outra.
> - A arquitetura apresenta uma limitação.
> - Há um risco técnico ainda não investigado.
> - Uma implementação existente precisa ser melhorada.
> - Existem oportunidades de evolução do sistema.
> - O projeto está pronto para atingir um novo marco de desenvolvimento.
>
> Essas descobertas precisam sobreviver à troca de IA.
>
> Não queremos que cada modelo precise redescobrir todas essas informações.
>
> # 3. PROJETE UMA CONTINUIDADE ESTRATÉGICA
>
> Analise a melhor maneira de incorporar essa capacidade à CTX existente.
>
> Não presuma que criar um `ROADMAP.md` isolado seja suficiente.
>
> Considere como separar:
>
> ### Estado atual
>
> O que o FOSS-Studio OS efetivamente possui hoje.
>
> ### Trabalho em andamento
>
> O que está sendo desenvolvido, onde parou e como continuar.
>
> ### Recomendações
>
> O que as IAs acreditam que deveria ser desenvolvido, corrigido ou investigado.
>
> ### Planejamento aprovado
>
> O que foi efetivamente escolhido como próximo trabalho.
>
> ### Decisões arquiteturais
>
> O que já foi estabelecido e não deve ser substituído por preferência de outra IA.
>
> Essas informações precisam ter fontes oficiais claras, sem duplicação de documentos e sem múltiplos roadmaps concorrentes.
>
> # 4. COMO AS RECOMENDAÇÕES DEVEM FUNCIONAR
>
> Quero preservar a iniciativa intelectual das IAs.
>
> Não quero que elas apenas executem tarefas que eu fornecer.
>
> Toda IA deve ser incentivada a observar o projeto criticamente e sugerir o que faria a seguir.
>
> Entretanto, precisamos de critérios de qualidade.
>
> Cada recomendação relevante deve apresentar:
>
> 1. Identificação e título.
> 2. Problema ou oportunidade identificada.
> 3. Evidências encontradas no código ou documentação.
> 4. Motivo pelo qual considera essa mudança necessária.
> 5. Benefícios esperados.
> 6. Riscos e possíveis efeitos colaterais.
> 7. Dependências e pré-requisitos.
> 8. Alternativas consideradas.
> 9. Critérios de conclusão verificáveis.
> 10. Prioridade sugerida e justificativa.
> 11. Grau de confiança da recomendação.
> 12. O que deveria acontecer antes dela, caso exista alguma dependência.
>
> Não aceite recomendações genéricas como "melhorar a segurança" ou "otimizar o kernel".
>
> Elas devem ser suficientemente específicas para outra IA compreender e investigar.
>
> Também estabeleça uma distinção entre:
>
> - Descoberta: algo observado no projeto.
> - Hipótese: algo que ainda precisa ser confirmado.
> - Recomendação: uma possível ação decorrente da análise.
> - Proposta: uma mudança formalmente descrita.
> - Tarefa aprovada: um trabalho autorizado.
> - Decisão: uma escolha arquitetural aprovada.
>
> Nenhuma recomendação deve se tornar uma tarefa aprovada automaticamente.
>
> # 5. EVITE A DEGRADAÇÃO DO PLANEJAMENTO
>
> Este ponto é essencial.
>
> Não permita que cada IA crie seu próprio roadmap independente.
>
> A próxima IA precisa encontrar as recomendações anteriores, mas também deve avaliar se continuam válidas.
>
> Implemente mecanismos para:
>
> - Detectar recomendações duplicadas.
> - Atualizar propostas existentes em vez de criar cópias.
> - Identificar recomendações já executadas.
> - Identificar recomendações que perderam relevância.
> - Preservar propostas rejeitadas ou substituídas e seus motivos.
> - Identificar dependências entre recomendações.
> - Evitar tarefas contraditórias.
> - Distinguir prioridade sugerida de prioridade aprovada.
>
> A IA pode questionar uma recomendação anterior, mas deve apresentar evidências e explicar por que ela deixou de ser válida.
>
> Não apague o histórico apenas para manter o roadmap limpo.
>
> A documentação deve preservar a evolução das ideias.
>
> # 6. COMPORTAMENTO DE TODAS AS IAs
>
> O protocolo futuro deve estabelecer dois momentos obrigatórios.
>
> ## Ao iniciar um trabalho
>
> A IA deverá:
>
> 1. Consultar o ponto de entrada da CTX.
> 2. Identificar o commit atual.
> 3. Entender o estado real do repositório.
> 4. Identificar o trabalho em andamento, quando existir.
> 5. Consultar o planejamento aprovado.
> 6. Consultar recomendações relacionadas à tarefa.
> 7. Verificar decisões e especificações aplicáveis.
> 8. Produzir um relatório de compreensão antes de implementar.
>
> Ela não deve começar uma tarefa nova ignorando o conhecimento acumulado.
>
> Também não deve tratar todas as recomendações anteriores como ordens. Deve verificar sua validade e respeitar a decisão do proprietário do projeto.
>
> ## Ao terminar ou interromper um trabalho
>
> A IA deverá registrar:
>
> 1. O que realizou.
> 2. O que efetivamente ficou implementado.
> 3. O que ainda não foi implementado.
> 4. Como a solução foi construída.
> 5. O que foi verificado e o que não foi.
> 6. Quais problemas permanecem.
> 7. Qual é a próxima ação concreta para continuar a tarefa.
> 8. Quais novas descobertas surgiram.
> 9. Quais recomendações considera importantes para o futuro.
> 10. Qual trabalho recomenda que seja realizado em seguida.
>
> O último item é obrigatório mesmo quando a tarefa foi concluída.
>
> Uma IA deve contribuir para o planejamento do projeto, não somente para sua tarefa atual.
>
> # 7. NÃO CONFUNDA DUAS RECOMENDAÇÕES DIFERENTES
>
> Existe uma diferença fundamental:
>
> **Próxima ação da tarefa:** o que a próxima IA deve fazer para continuar uma implementação interrompida.
>
> **Próxima recomendação do projeto:** o que deveria ser desenvolvido depois, considerando o estado geral do FOSS-Studio OS.
>
> Essas duas informações devem ser registradas separadamente.
>
> Exemplo:
>
> - Próxima ação da tarefa: finalizar a integração do componente X.
> - Próxima recomendação do projeto: implementar testes automatizados para a inicialização.
>
> A segunda recomendação não deve substituir nem interromper a primeira.
>
> # 8. A PRÓXIMA IA PRECISA HERDAR O PLANEJAMENTO
>
> Projete um procedimento para que a próxima IA consiga reconstruir o contexto estratégico.
>
> Ela deve conseguir responder:
>
> - Qual é o estado atual do projeto?
> - O que está sendo desenvolvido?
> - O que já foi decidido?
> - Quais trabalhos foram concluídos?
> - O que ainda está pendente?
> - Quais recomendações foram feitas pelas IAs anteriores?
> - Por que essas recomendações foram feitas?
> - Quais ainda fazem sentido?
> - Qual é o próximo trabalho aprovado?
> - Que oportunidades ainda aguardam avaliação?
>
> Não basta entregar um resumo.
>
> A próxima IA deve ter referências para consultar as evidências originais.
>
> Links para documentos não substituem sua leitura. Indique explicitamente quais arquivos precisam ser consultados e em qual ordem.
>
> # 9. GOVERNANÇA E PROTEÇÃO ARQUITETURAL
>
> Todas as IAs podem analisar, questionar e propor melhorias.
>
> Entretanto:
>
> - Nenhuma IA pode aprovar suas próprias propostas.
> - Nenhuma IA pode alterar unilateralmente decisões arquiteturais.
> - Nenhuma IA pode substituir um design aprovado por preferência própria.
> - Nenhuma IA pode ignorar trabalhos anteriores sem justificativa.
> - Nenhuma IA pode inventar que um teste foi executado.
> - Nenhuma IA pode transformar hipóteses em fatos.
> - Nenhuma IA pode remover recomendações antigas sem preservar seu histórico.
>
> Somente eu aprovo prioridades definitivas, mudanças de direção e decisões arquiteturais relevantes.
>
> A metodologia deve estimular iniciativa sem conceder autoridade indevida.
>
> # 10. SUA ANÁLISE E IMPLEMENTAÇÃO
>
> Agora execute o seguinte processo:
>
> ### Etapa 1 — Inspeção
>
> Leia a estrutura atual de `/CTX`.
>
> Analise os documentos existentes e o estado atual do FOSS-Studio OS.
>
> Considere também todo o conhecimento que você adquiriu durante o trabalho realizado nesta conversa.
>
> Não presuma que a proposta deste prompt é perfeita.
>
> ### Etapa 2 — Projeto da solução
>
> Defina a melhor arquitetura documental para implementar a continuidade estratégica.
>
> Priorize simplicidade, clareza, ausência de redundância e facilidade de entendimento por modelos diferentes.
>
> Não crie documentos apenas para preencher uma estrutura.
>
> Cada arquivo precisa ter uma responsabilidade única.
>
> ### Etapa 3 — Aproveitamento do conhecimento atual
>
> Antes de encerrar, registre suas próprias descobertas e recomendações produzidas durante o desenvolvimento.
>
> Não descarte informações que existem apenas na sua conversa atual.
>
> Identifique quais são fatos verificados, hipóteses, recomendações e decisões ainda não aprovadas.
>
> ### Etapa 4 — Implementação documental
>
> Atualize somente os arquivos necessários dentro de `/CTX`.
>
> Não modifique o código do sistema nesta tarefa.
>
> Não substitua documentos existentes sem verificar seu conteúdo e preservar informações importantes.
>
> ### Etapa 5 — Validação
>
> Verifique:
>
> - Coerência entre os documentos.
> - Ausência de roadmaps duplicados.
> - Ausência de recomendações contraditórias sem explicação.
> - Separação entre propostas e decisões aprovadas.
> - Continuidade entre tarefa atual e próximas tarefas.
> - Clareza das instruções para uma IA que nunca viu esta conversa.
> - Facilidade para localizar informações.
> - Compatibilidade com o fluxo de patches Git.
>
> ### Etapa 6 — Handoff
>
> Produza uma passagem de trabalho suficientemente completa para que outra IA possa assumir.
>
> Inclua seu diagnóstico sobre o estado atual e sua recomendação de próximo trabalho.
>
> ---
>
> # 11. REQUISITOS DA ENTREGA
>
> Entregue:
>
> 1. Proposta da arquitetura final de continuidade estratégica.
> 2. Explicação das responsabilidades dos documentos novos e existentes.
> 3. Protocolo de entrada e saída de todas as IAs.
> 4. Mecanismo de registro, avaliação e evolução das recomendações.
> 5. Estado atualizado do trabalho atual.
> 6. Recomendações que você identificou para o FOSS-Studio OS.
> 7. Sua recomendação de próximo trabalho, fundamentada em evidências.
> 8. Patch Git mailbox compatível com `git am`, com SHA completo do commit-base.
>
> O patch deve conter exclusivamente alterações na CTX.
>
> Não declare sucesso se não conseguir verificar a base do patch ou a consistência dos documentos.
>
> Se não puder modificar diretamente o repositório, entregue os arquivos e o patch.
>
> # 13. REVISÃO INDEPENDENTE E FISCALIZAÇÃO ENTRE IAs
>
> Este é um requisito obrigatório da metodologia CTX.
>
> Nenhuma IA deve confiar cegamente no trabalho produzido por outra IA, mesmo quando ele estiver documentado, possuir checkpoints, tiver sido descrito como concluído ou apresentar testes registrados.
>
> A CTX deve permitir que cada IA que assumir o desenvolvimento verifique criticamente o trabalho anterior antes de continuar. O objetivo não é fazer todas as IAs refazerem o projeto inteiro, mas impedir que erros, decisões incompatíveis, implementações ruins ou regressões sejam herdados e ampliados silenciosamente.
>
> ## A. Revisão obrigatória ao assumir o trabalho
>
> Antes de continuar uma implementação ou iniciar uma tarefa que dependa de código existente, a IA deverá:
>
> 1. Identificar o commit atual e o último checkpoint conhecido.
> 2. Consultar o histórico de commits e os patches relevantes desde a última revisão registrada.
> 3. Examinar as alterações reais no código, não apenas os relatórios ou as afirmações da IA anterior.
> 4. Comparar as alterações com a tarefa original, o escopo autorizado, as especificações e os designs aprovados.
> 5. Conferir a compatibilidade com ADRs, interfaces, contratos, dependências e invariantes aplicáveis.
> 6. Identificar alterações fora do escopo, código duplicado, funcionalidades sobrepostas e mudanças desnecessárias.
> 7. Procurar erros lógicos, regressões, incompatibilidades, dependências quebradas e tratamento inadequado de falhas.
> 8. Avaliar riscos de segurança, estabilidade, inicialização, atualização e integridade, conforme a área afetada.
> 9. Examinar os testes disponíveis e verificar quais resultados são realmente comprovados.
> 10. Conferir se a CTX descreve corretamente o estado atual do código e registrar divergências encontradas.
>
> A revisão deve ser proporcional ao impacto da mudança. Alterações pequenas exigem uma revisão focada; mudanças em arquitetura, boot, kernel, memória, segurança, armazenamento, atualização ou interfaces fundamentais exigem uma revisão mais ampla das dependências e dos efeitos colaterais.
>
> A IA não deve afirmar que revisou arquivos, commits, testes ou comportamentos aos quais não teve acesso.
>
> ## B. Classificação dos problemas encontrados
>
> Toda ocorrência relevante deverá ser registrada com severidade:
>
> - **CRITICAL:** risco de corrupção de dados, comprometimento grave, falha estrutural ou perda de controle do sistema.
> - **HIGH:** quebra de funcionalidades importantes, violação de arquitetura aprovada, incompatibilidade relevante ou regressão grave.
> - **MEDIUM:** erro funcional, inconsistência, dependência incorreta ou regressão com impacto limitado.
> - **LOW:** problema menor, fragilidade localizada ou melhoria de qualidade sem impacto imediato significativo.
> - **INFO:** observação, dívida técnica ou oportunidade que não representa necessariamente um defeito.
>
> A classificação deve ser justificada pelo impacto e pelas evidências. Não use severidade elevada apenas para defender uma preferência de implementação.
>
> ## C. Tratamento dos problemas
>
> Quando encontrar um problema, a IA deverá:
>
> 1. Descrever precisamente o problema.
> 2. Apontar os arquivos, símbolos, commits ou patches relacionados.
> 3. Apresentar evidências reproduzíveis ou explicar o limite da evidência disponível.
> 4. Explicar o impacto e os componentes potencialmente afetados.
> 5. Identificar se o problema viola uma especificação, decisão, contrato ou critério de aceitação.
> 6. Recomendar correção, contenção ou investigação adicional.
> 7. Indicar se é seguro continuar outras partes da tarefa enquanto o problema permanece.
> 8. Registrar o resultado na CTX, preservando a origem e o histórico da ocorrência.
>
> Problemas CRITICAL devem interromper a continuação de trabalhos que possam ampliar o dano até que sejam corrigidos ou explicitamente tratados pelo proprietário do projeto. Problemas HIGH devem ser resolvidos ou ter sua aceitação e plano de tratamento explicitamente autorizados antes de integrar a alteração afetada. Problemas MEDIUM, LOW e INFO devem ser registrados e tratados conforme impacto, dependências e prioridade aprovada.
>
> A IA não deve corrigir unilateralmente um problema se a correção exigir mudança de arquitetura, alteração de decisão aprovada, ampliação relevante de escopo ou escolha que pertença ao proprietário. Nesses casos, deverá apresentar uma proposta fundamentada e aguardar autorização.
>
> ## D. Diferenciar defeito de preferência
>
> A revisão independente não é uma oportunidade para cada IA impor seu próprio estilo ou redesenhar o sistema.
>
> Não são defeitos, por si só:
>
> - Preferir outra linguagem, biblioteca ou tecnologia.
> - Preferir outra organização de arquivos.
> - Considerar uma implementação menos elegante que uma alternativa pessoal.
> - Discordar de uma decisão aprovada sem demonstrar impacto técnico concreto.
>
> Uma crítica deve apontar uma falha verificável, risco, violação de requisito, incompatibilidade, custo relevante ou limitação demonstrável.
>
> Se existir uma alternativa potencialmente melhor, mas a implementação atual cumprir as especificações e os requisitos, registre-a como recomendação ou proposta, sem substituir o design aprovado.
>
> ## E. Quando nenhum problema for encontrado
>
> A IA deverá registrar que realizou a revisão, incluindo:
>
> - Escopo examinado.
> - Commits, patches e arquivos analisados.
> - Especificações e decisões consultadas.
> - Testes ou verificações efetivamente realizados.
> - Problemas encontrados, se houver.
> - Limitações da revisão e áreas não verificadas.
>
> A ausência de problemas encontrados não significa que o código esteja livre de defeitos. Use formulações proporcionais à evidência, como "nenhum problema identificado no escopo revisado".
>
> ## F. Revisão e execução de testes
>
> A IA deverá distinguir claramente:
>
> - Revisão estática do código.
> - Análise de documentação e contratos.
> - Testes que foram efetivamente executados.
> - Resultados de testes fornecidos por outra pessoa ou por CI.
> - Testes recomendados, mas ainda não executados.
>
> Nunca declarar compilação, teste, execução em hardware ou validação prática como concluídos sem evidência de que realmente ocorreram.
>
> Quando a IA não tiver ambiente para executar os testes, deve indicar exatamente quais verificações não pôde realizar e fornecer comandos ou procedimentos reproduzíveis para que sejam executados localmente ou pelo CI.
>
> ## G. Registro permanente da revisão
>
> A CTX deve manter um registro rastreável das revisões relevantes. O mecanismo documental deve evitar duplicação e permitir identificar:
>
> - Identificador da revisão.
> - Commit ou intervalo de commits revisado.
> - Tarefa e componentes abrangidos.
> - Especificações e decisões utilizadas como referência.
> - Problemas encontrados e respectivas severidades.
> - Correções realizadas ou propostas.
> - Problemas ainda pendentes.
> - Testes realmente executados e seus resultados.
> - Limitações da revisão.
> - Estado final: aprovado, aprovado com pendências, bloqueado ou não verificável.
>
> Não crie um relatório separado para cada pequena alteração quando isso gerar burocracia desnecessária. Escolha um registro central ou vincule a revisão ao handoff e à tarefa correspondente, preservando rastreabilidade.
>
> Uma correção posterior não deve apagar o registro do problema original. Deve atualizar seu estado e apontar o commit ou patch que o resolveu.
>
> ## H. Obrigação da IA seguinte
>
> Toda IA que assumir o projeto deverá verificar se existe uma revisão anterior e se ela cobre os commits atuais.
>
> Se houver commits posteriores ainda não revisados, deverá revisar essas alterações antes de construir sobre elas.
>
> Se uma revisão anterior identificar problemas pendentes, a IA deverá considerá-los ao planejar a continuação. Não poderá ignorá-los sem justificativa documentada.
>
> A IA seguinte também poderá identificar erros que passaram despercebidos pelas anteriores. Deve registrá-los com evidências, mesmo que isso signifique questionar um trabalho anteriormente descrito como concluído.
>
> A documentação ou aprovação de uma IA anterior não constitui prova definitiva de qualidade.
>
> ## I. Independência e limites da fiscalização
>
> A revisão deve ser feita com base no código, histórico, testes, especificações e evidências disponíveis, sem confiar cegamente nas conclusões da IA anterior.
>
> Entretanto, não afirme independência externa quando a revisão for feita pela mesma IA que produziu a implementação. Sempre registre se a revisão foi:
>
> - **SELF-REVIEW:** revisão do próprio trabalho.
> - **CROSS-REVIEW:** revisão por outra IA ou pessoa, em uma análise separada.
> - **AUTOMATED:** verificações automatizadas, como compilação, testes ou CI.
> - **HUMAN-REVIEW:** revisão humana.
>
> Esses tipos podem coexistir. Uma revisão por outra IA não substitui testes automatizados, e testes automatizados não substituem análise técnica.
>
> O objetivo é permitir que as IAs fiscalizem o trabalho umas das outras sem criar mudanças arbitrárias, ciclos intermináveis de revisão ou falsas garantias de qualidade.
>
> ## J. Regra fundamental
>
> **Toda IA herda o conhecimento das anteriores, mas não herda automaticamente a confiança nas implementações delas.**
>
> Ela deve preservar o que estiver correto, continuar o que estiver incompleto, corrigir o que estiver comprovadamente errado e propor mudanças quando houver justificativa técnica. Deve fazer isso respeitando as decisões aprovadas e a autoridade do proprietário do projeto.
>
> ---
>
> ---
>
> # PRINCÍPIO FUNDAMENTAL
>
> Queremos preservar uma característica valiosa das IAs: sua capacidade de identificar oportunidades e pensar no que deve acontecer em seguida.
>
> Não queremos modelos passivos, que apenas obedecem a uma lista de tarefas.
>
> Queremos modelos capazes de contribuir intelectualmente para a evolução do FOSS-Studio OS, acumulando descobertas, recomendações e conhecimento técnico de maneira organizada.
>
> Uma IA deve poder terminar seu trabalho e deixar não apenas o código, mas também uma compreensão melhor do projeto e caminhos fundamentados para sua evolução.
>
> A próxima IA deve aproveitar esse conhecimento, verificar sua validade e continuar construindo sobre ele.
>
> **O projeto deve acumular inteligência de desenvolvimento, mesmo quando todas as IAs, suas conversas e seus provedores forem diferentes.**