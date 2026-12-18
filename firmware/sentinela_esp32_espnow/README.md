# Sentinela da estufa — variante ESP-NOW

Cópia isolada da versão Beta, com a mesma lógica de sensores, alarmes,
ventoinha, Wi-Fi e nuvem, acrescida do transporte ESP-NOW para o Sentinela Hub.
O firmware normal em `../sentinela_esp32` não é alterado por esta variante.

## Importante

- validado em bancada em 18/12/2026 com o Hub `hub-0.2.0`: leituras chegam ao
  Hub, e silenciar/reativar alarme pelo Hub são aplicados;
- pacotes possuem versão, sequência e CRC;
- criptografia ESP-NOW/LMK ainda deve ser ativada durante o pareamento;
- quando perde o hub e não está conectado ao Wi-Fi, percorre canais 1–13.
  Conectada ao Wi-Fi, fica no canal do roteador, e o hub precisa estar no
  mesmo canal (entrando no mesmo Wi-Fi ou repetidor);
- o callback do rádio só copia o comando; ele é aplicado no loop, com as
  mesmas regras de timestamp (LWW) do `/sincronizar` local;
- o controle local nunca depende do rádio.

Para conferir se a gravação pegou: o `/log` mostra `ESP-NOW iniciado` no boot
e, quando o hub responde, `ESP-NOW: hub encontrado`.

Atualização pelo Wi-Fi: página `/atualizar` do próprio aparelho, com o `.bin`
compilado desta pasta.

Abra a pasta inteira na Arduino IDE e compile o arquivo
`sentinela_esp32_espnow.ino` com as mesmas bibliotecas da versão Beta.
