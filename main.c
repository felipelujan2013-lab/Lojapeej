#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/stat.h>
#include <orbis/libkernel.h>
#include <orbis/Sysmodule.h>
#include <orbis/UserService.h>
#include <orbis/SystemService.h>
#include <orbis/CommonDialog.h>
#include <orbis/MsgDialog.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Http.h>
/* evita conflito de pid_t com o libjbc */
#define pid_t jbc_pid_t
#include "jailbreak.h"
#undef pid_t

/* Link do seu catalogo */
#define CATALOGO "https://raw.githubusercontent.com/felipelujan2013-lab/Lojapeej/main/catalogo.txt"

static int tpl;
static char lista[16384];

static void iniciar_dialogo(OrbisMsgDialogParam *p) {
    memset(p, 0, sizeof(*p));
    p->baseParam.size = sizeof(p->baseParam);
    p->baseParam.magic = (uint32_t)(ORBIS_COMMON_DIALOG_MAGIC_NUMBER + (uint64_t)&p->baseParam);
    p->size = sizeof(*p);
}

/* 1 = Sim, 0 = Nao */
static int perguntar(const char *texto) {
    OrbisMsgDialogParam p;
    OrbisMsgDialogUserMessageParam m;
    OrbisMsgDialogResult r;
    iniciar_dialogo(&p);
    memset(&m, 0, sizeof(m));
    memset(&r, 0, sizeof(r));
    m.msg = texto;
    m.buttonType = ORBIS_MSG_DIALOG_BUTTON_TYPE_YESNO;
    p.mode = ORBIS_MSG_DIALOG_MODE_USER_MSG;
    p.userMsgParam = &m;
    sceMsgDialogInitialize();
    if (sceMsgDialogOpen(&p) < 0) { sceMsgDialogTerminate(); return 0; }
    while (sceMsgDialogUpdateStatus() != ORBIS_COMMON_DIALOG_STATUS_FINISHED)
        sceKernelUsleep(16000);
    sceMsgDialogGetResult(&r);
    sceMsgDialogTerminate();
    return r.buttonId == ORBIS_MSG_DIALOG_BUTTON_ID_YES;
}

/* Baixa url para um arquivo (destino) ou para a memoria (buf) */
static int baixar(const char *url, const char *destino, char *buf, size_t max) {
    static char bloco[65536];
    int conn, req = -1, status = 0, n = -1, ok = 0;
    size_t total = 0;
    FILE *f = NULL;

    conn = sceHttpCreateConnectionWithURL(tpl, url, 1);
    if (conn < 0) return 0;
    req = sceHttpCreateRequestWithURL(conn, 0, url, 0);
    if (req < 0 || sceHttpSendRequest(req, NULL, 0) < 0) goto fim;
    sceHttpGetStatusCode(req, &status);
    if (status != 200) goto fim;
    if (destino && !(f = fopen(destino, "wb"))) goto fim;

    while ((n = sceHttpReadData(req, bloco, sizeof(bloco))) > 0) {
        if (f) {
            if (fwrite(bloco, 1, n, f) != (size_t)n) { n = -1; break; }
        } else {
            if (total + n >= max) { n = -1; break; }
            memcpy(buf + total, bloco, n);
            total += n;
        }
    }
    ok = (n == 0);
    if (buf) buf[total] = 0;
fim:
    if (f && fclose(f) != 0) ok = 0;
    if (!ok && destino) remove(destino);
    if (req >= 0) sceHttpDeleteRequest(req);
    sceHttpDeleteConnection(conn);
    return ok;
}

int main(void) {
    struct jbc_cred cred;
    char texto[512], caminho[256];

    sceSystemServiceHideSplashScreen();
    sceUserServiceInitialize(NULL);
    sceSysmoduleLoadModule(ORBIS_SYSMODULE_MESSAGE_DIALOG);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP);
    sceCommonDialogInitialize();

    /* sai da sandbox para gravar em /data/pkg */
    jbc_get_cred(&cred);
    jbc_jailbreak_cred(&cred);
    jbc_set_cred(&cred);
    mkdir("/data/pkg", 0777);

    sceNetInit();
    int net = sceNetPoolCreate("loja", 64 * 1024, 0);
    int ssl = sceSslInit(512 * 1024);
    int http = sceHttpInit(net, ssl, 1024 * 1024);
    tpl = sceHttpCreateTemplate(http, "PeekLoja/1.0", 2, 1);

    if (!baixar(CATALOGO, NULL, lista, sizeof(lista))) {
        perguntar("Nao consegui baixar o catalogo. Verifique a internet e o link.");
    } else {
        /* cada linha: Nome|URL do pkg */
        for (char *linha = strtok(lista, "\r\n"); linha; linha = strtok(NULL, "\r\n")) {
            char *url = strchr(linha, '|');
            if (linha[0] == '#' || !url) continue;
            *url++ = 0;
            snprintf(texto, sizeof(texto), "%s\n\nBaixar este jogo?", linha);
            if (!perguntar(texto)) continue;

            const char *nome = strrchr(url, '/');
            nome = nome ? nome + 1 : "jogo.pkg";
            snprintf(caminho, sizeof(caminho), "/data/pkg/%s", nome);
            /* a tela fica parada enquanto baixa */
            int ok = baixar(url, caminho, NULL, 0);
            perguntar(ok ? "Baixado! Instale pelo Package Installer do GoldHEN."
                         : "Falha no download.");
        }
        perguntar("Fim do catalogo. Feche o app pelo botao PS.");
    }
    for (;;) sceKernelUsleep(100000);
}
