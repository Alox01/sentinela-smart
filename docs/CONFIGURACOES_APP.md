# Configurações do app

A engrenagem da tela de estufas abre **Configurações**: o que vale para o app
inteiro, e não para uma estufa só. O que é de uma estufa fica na gaveta dela
(tela de monitoramento → menu).

| Item | O que faz | Onde fica guardado |
|---|---|---|
| Notificações | Quais alarmes chegam e como tocam, e a chave geral Normal/Silencioso/Desligado. Ver `NOTIFICACOES_PUSH.md`. | No celular |
| Ventoinha | Quando a ventoinha liga e desliga e a recuperação, **em todas as estufas cadastradas**. | Em cada aparelho |
| Conexão local | Como o app procura as estufas na propriedade: Automático (direto, depois Hub), Hub primeiro, ou Sem Hub. | No celular |
| Modo escuro | Escuro (padrão) ou claro. As cores vêm de `Cores` (`lib/tema/cores.dart`). | No celular |

## O que é do celular e o que é do aparelho

O que fica **no celular** só muda este celular. O que fica **no aparelho** vale
para todos os celulares que têm acesso àquela estufa — inclusive os que
receberam acesso por QR. Estufa que não está cadastrada neste celular nunca é
tocada: cada comando leva o `idHardware` e a chave daquele aparelho.

## Ventoinha (21/12/2026)

`lib/features/ventoinha/`. Ao abrir, o app pergunta a cada estufa do celular,
em paralelo, o que está valendo (`buscarStatus()`), e separa:

- as que têm a opção — recebem o que for salvo;
- as de **firmware antigo** (respondem sem `ventoinhaConfig`) — ficam de fora;
- as que **não responderam** — ficam de fora desta vez.

A tela mostra a configuração da primeira estufa com a opção e avisa se elas
estão diferentes entre si. Os controles:

- **Liga quando cair** X °F abaixo do ajuste (0,5 a 5) e **desliga quando
  passar** Y °F acima (0 a 5), em passos de 0,5, com botões − e +. Abaixo de
  1 °F de folga entre os dois aparece um aviso: o relé gasta mais.
- **Recuperação após resfriamento forte**: liga ou desliga o ciclo de 5 min
  ligada / 2 min parada que entra a 20 °F abaixo do ajuste.
- **Padrão**: cada aparelho volta ao padrão de fábrica **da versão dele** (a
  Pessoal desliga no ajuste; as outras 0,5 acima). Por isso o app não manda um
  valor fixo: usa o `ventoinhaConfigPadrao` que cada um relatou.

Salvar mostra quantas estufas receberam e por que as outras não. Vai pelo
Wi-Fi direto ou pela nuvem; pelo Hub não (o rádio não tem o campo). As regras
e o formato estão em `CONTRATO_API.md` e o motivo em `HISTORICO_FIRMWARE.md`.
