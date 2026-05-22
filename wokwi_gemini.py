import re
import time
import os
import sys
import google.genai as genai

sys.stdout.reconfigure(encoding="utf-8")

CHAVE_API = ""
MODELO = "gemini-2.5-flash"
ARQUIVO_LOG = "wokwi-serial.log"

prompt_sistema = open("prompt.txt", encoding="utf-8").read()


def extrair_dados(bloco):
    campos = {
        "temperatura": r"Temperatura\s*:\s*([\d.]+)",
        "umidade":     r"Umidade\s*:\s*([\d.]+)",
        "acel_x":      r"Acel X\s*:\s*([-\d.]+)",
        "acel_y":      r"Acel Y\s*:\s*([-\d.]+)",
        "acel_z":      r"Acel Z\s*:\s*([-\d.]+)",
    }
    dados = {}
    for k, p in campos.items():
        m = re.search(p, bloco)
        if m:
            dados[k] = float(m.group(1))
    return dados if len(dados) == 5 else None


def montar_mensagem(d):
    return (
        f"{prompt_sistema}\n\n"
        f"=== DADOS DOS SENSORES ===\n"
        f"Temperatura:  {d['temperatura']:.1f} graus C\n"
        f"Umidade:      {d['umidade']:.1f} %\n"
        f"Aceleracao X: {d['acel_x']:.2f} m/s2\n"
        f"Aceleracao Y: {d['acel_y']:.2f} m/s2\n"
        f"Aceleracao Z: {d['acel_z']:.2f} m/s2\n"
    )


def cor_led(resposta, temp):
    r = resposta.upper()
    if "CRITICO" in r or temp > 35.0:
        return "VERMELHO [CRITICO]"
    if "ALERTA" in r or temp > 28.0:
        return "AMARELO  [ALERTA]"
    return "VERDE    [NORMAL]"


def ler_log(caminho):
    while not os.path.exists(caminho):
        print("Aguardando simulacao iniciar...", flush=True)
        time.sleep(2)

    with open(caminho, encoding="utf-8", errors="ignore") as f:
        f.seek(0, 2)
        print(f"Lendo dados do ESP32...\n", flush=True)
        while True:
            linha = f.readline()
            if not linha:
                time.sleep(0.1)
                continue
            yield linha.strip()


def main():
    cliente = genai.Client(api_key=CHAVE_API)
    buffer = ""

    for linha in ler_log(ARQUIVO_LOG):
        if not linha:
            continue

        print(f"[ESP32] {linha}", flush=True)
        buffer += linha + "\n"

        if "======" in linha and "LEITURA" not in linha:
            dados = extrair_dados(buffer)
            if dados:
                print("\nEnviando para o Gemini...", flush=True)
                resposta = cliente.models.generate_content(
                    model=MODELO,
                    contents=montar_mensagem(dados),
                )
                texto = resposta.text.strip()
                print(f"\n{'-'*50}")
                print(f"Resposta Gemini:\n{texto}")
                print(f"LED: {cor_led(texto, dados['temperatura'])}")
                print(f"{'-'*50}\n", flush=True)
            buffer = ""


if __name__ == "__main__":
    main()
