#!/bin/sh
# Todo softAP() de firmware que usa longo alcance (WIFI_PROTOCOL_LR) precisa
# fixar o AP em 11b/g/n no mesmo arquivo. Sem isso o LR guardado na memoria do
# Wi-Fi vale tambem para o AP, que sobe "com sucesso" e fica invisivel para
# celular e PC. Foi o que sumiu com a rede Sentinela-Config em 21/12/2026.
# Regra completa em docs/CONVENCOES.md, "Radio".
falhou=0
for pasta in firmware/sentinela_esp32 firmware/sentinela_hub_tembed/src; do
  grep -rqs "WIFI_PROTOCOL_LR" "$pasta" || continue
  for arquivo in $(grep -rls "softAP(" "$pasta"); do
    if ! grep -q "esp_wifi_set_protocol(WIFI_IF_AP" "$arquivo"; then
      echo "ERRO: $arquivo chama softAP() sem fixar o AP em 11b/g/n."
      echo "      Veja docs/CONVENCOES.md, secao Radio."
      falhou=1
    fi
  done
done
[ "$falhou" -eq 0 ] && echo "Radio: todo AP fixado em 11b/g/n."
exit "$falhou"
