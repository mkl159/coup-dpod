#!/bin/zsh
# Envoie le programme dans un pod branché en USB (prise de l'ESP32, pas celle de charge).
cd "${0:A:h}" || exit 1
OUTILS="$HOME/Library/Application Support/Pods/esptool"
if [[ ! -x "$OUTILS/bin/esptool.py" ]]; then
  echo "Première utilisation : téléchargement de l'outil d'envoi…"
  python3 -m venv "$OUTILS" && "$OUTILS/bin/pip" -q install "esptool==4.8.1" || { echo "Échec : vérifie la connexion internet."; read -k1; exit 1; }
fi
while true; do
  echo; echo "Branche l'ESP32 en USB (batterie J1 débranchée), puis appuie sur Entrée (q pour quitter)."
  read -r r; [[ "$r" == q ]] && exit 0
  if "$OUTILS/bin/esptool.py" --chip esp32c3 --baud 460800 write_flash 0x0 pod.bin; then
    echo; echo "✅ C'est bon. Débranche et passe au pod suivant."
  else
    echo; echo "❌ Pas trouvé. Débranche, garde BOOT appuyé, rebranche, relâche BOOT, puis réessaie."
  fi
done
