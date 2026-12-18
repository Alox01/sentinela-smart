# Sentinela da estufa — variante ESP-NOW

Cópia isolada da versão Beta, com a mesma lógica de sensores, alarmes,
ventoinha, Wi-Fi e nuvem, acrescida do transporte ESP-NOW para o Sentinela Hub.
O firmware normal em `../sentinela_esp32` não é alterado por esta variante.

## Importante

- protótipo ainda não validado no ESP32 físico;
- pacotes possuem versão, sequência e CRC;
- criptografia ESP-NOW/LMK ainda deve ser ativada durante o pareamento;
- quando perde o hub e não está conectado ao Wi-Fi, percorre canais 1–13;
- o controle local nunca depende do rádio.

Abra a pasta inteira na Arduino IDE e compile o arquivo
`sentinela_esp32_espnow.ino` com as mesmas bibliotecas da versão Beta.
