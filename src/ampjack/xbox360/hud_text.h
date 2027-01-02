// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * The headset panel's words in the 9 languages of AnyLink 360 (hud_state.lang; the numbers are
 * lang.h's: 0 EN, 1 ES, 2 PT, 3 FR, 4 RU, 5 PL, 6 DE, 7 ZH, 8 DA). Included by hud_panel.c only.
 *
 * One byte per character, so every width in hud_panel.h still holds: 0x80 + k is glyph k of
 * HT_FONT (the accented and Cyrillic capitals the 5 x 7 font lacks; a Cyrillic letter that
 * looks like a Latin one is written with that one). The comment on each line is the text as it
 * reads. tests/host/test_hud_language.cpp proves that every text fits in its place.
 */
#ifndef XBOX360_HUD_TEXT_H
#define XBOX360_HUD_TEXT_H

#define HT_LANGS 9

static const u8 HT_FONT[][7] = {
	{ 0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00 }, /* ' */
	{ 0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08 }, /* , */
	{ 0x02, 0x04, 0x0E, 0x11, 0x1F, 0x11, 0x11 }, /* Á */
	{ 0x08, 0x04, 0x0E, 0x11, 0x1F, 0x11, 0x11 }, /* À */
	{ 0x0D, 0x16, 0x0E, 0x11, 0x1F, 0x11, 0x11 }, /* Ã */
	{ 0x0A, 0x00, 0x0E, 0x11, 0x1F, 0x11, 0x11 }, /* Ä */
	{ 0x02, 0x04, 0x1F, 0x10, 0x1E, 0x10, 0x1F }, /* É */
	{ 0x04, 0x0A, 0x1F, 0x10, 0x1E, 0x10, 0x1F }, /* Ê */
	{ 0x02, 0x04, 0x0E, 0x04, 0x04, 0x04, 0x0E }, /* Í */
	{ 0x02, 0x04, 0x0E, 0x11, 0x11, 0x11, 0x0E }, /* Ó */
	{ 0x0D, 0x16, 0x0E, 0x11, 0x11, 0x11, 0x0E }, /* Õ */
	{ 0x0A, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E }, /* Ö */
	{ 0x02, 0x04, 0x11, 0x11, 0x11, 0x11, 0x0E }, /* Ú */
	{ 0x0A, 0x00, 0x11, 0x11, 0x11, 0x11, 0x0E }, /* Ü */
	{ 0x02, 0x04, 0x0F, 0x10, 0x10, 0x10, 0x0F }, /* Ć */
	{ 0x02, 0x04, 0x0F, 0x10, 0x0E, 0x01, 0x1E }, /* Ś */
	{ 0x02, 0x04, 0x1F, 0x02, 0x04, 0x08, 0x1F }, /* Ź */
	{ 0x04, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F }, /* Ż */
	{ 0x0E, 0x11, 0x10, 0x11, 0x0E, 0x04, 0x0C }, /* Ç */
	{ 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x12, 0x03 }, /* Ą */
	{ 0x1F, 0x10, 0x1E, 0x10, 0x1F, 0x02, 0x03 }, /* Ę */
	{ 0x10, 0x10, 0x14, 0x18, 0x10, 0x10, 0x1F }, /* Ł */
	{ 0x1F, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x1E }, /* Б */
	{ 0x1F, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10 }, /* Г */
	{ 0x06, 0x0A, 0x0A, 0x0A, 0x0A, 0x1F, 0x11 }, /* Д */
	{ 0x15, 0x15, 0x0E, 0x04, 0x0E, 0x15, 0x15 }, /* Ж */
	{ 0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E }, /* З */
	{ 0x11, 0x11, 0x13, 0x15, 0x19, 0x11, 0x11 }, /* И */
	{ 0x15, 0x11, 0x13, 0x15, 0x19, 0x11, 0x11 }, /* Й */
	{ 0x07, 0x09, 0x09, 0x09, 0x09, 0x09, 0x11 }, /* Л */
	{ 0x1F, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11 }, /* П */
	{ 0x11, 0x11, 0x11, 0x0F, 0x01, 0x11, 0x0E }, /* У */
	{ 0x04, 0x0E, 0x15, 0x15, 0x15, 0x0E, 0x04 }, /* Ф */
	{ 0x11, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x01 }, /* Ч */
	{ 0x15, 0x15, 0x15, 0x15, 0x15, 0x15, 0x1F }, /* Ш */
	{ 0x18, 0x08, 0x08, 0x0E, 0x09, 0x09, 0x0E }, /* Ъ */
	{ 0x11, 0x11, 0x11, 0x19, 0x15, 0x15, 0x19 }, /* Ы */
	{ 0x10, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x1E }, /* Ь */
	{ 0x0E, 0x11, 0x01, 0x07, 0x01, 0x11, 0x0E }, /* Э */
	{ 0x12, 0x15, 0x15, 0x1D, 0x15, 0x15, 0x12 }, /* Ю */
	{ 0x0F, 0x11, 0x11, 0x0F, 0x05, 0x09, 0x11 }, /* Я */
	{ 0x0D, 0x16, 0x11, 0x19, 0x15, 0x13, 0x11 }, /* Ñ */
	{ 0x08, 0x04, 0x1F, 0x10, 0x1E, 0x10, 0x1F }, /* È */
	{ 0x04, 0x0A, 0x0E, 0x11, 0x11, 0x11, 0x0E }, /* Ô */
	{ 0x02, 0x04, 0x11, 0x19, 0x15, 0x13, 0x11 }, /* Ń */
	{ 0x12, 0x12, 0x12, 0x12, 0x12, 0x1F, 0x01 }, /* Ц */
	{ 0x15, 0x15, 0x15, 0x15, 0x15, 0x1F, 0x01 }, /* Щ */
	{ 0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04 }, /* ? */
	{ 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 }, /* ( */
	{ 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 }, /* ) */
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F }, /* _ */
	{ 0x0F, 0x14, 0x14, 0x1E, 0x14, 0x14, 0x17 }, /* Æ */
	{ 0x0F, 0x13, 0x15, 0x15, 0x15, 0x19, 0x1E }, /* Ø */
	{ 0x04, 0x00, 0x0E, 0x11, 0x1F, 0x11, 0x11 }, /* Å */
};

enum hud_text {
	HT_BALANCE,
	HT_VOLUME,
	HT_SIDETONE,
	HT_MIC_VOL,
	HT_GATE,
	HT_TONE,
	HT_TEAM_VOL,
	HT_TEAM_CH,
	HT_MIC_TEST,
	HT_PRESET,
	HT_SURROUND,
	HT_BASS,
	HT_MIDS,
	HT_TREBLE,
	HT_DEMO,
	HT_H_BALANCE,
	HT_H_VOLUME,
	HT_H_SIDETONE,
	HT_H_MIC_VOL,
	HT_H_GATE,
	HT_H_TONE,
	HT_H_TEAM_VOL,
	HT_H_TEAM_CH,
	HT_H_MIC_TEST,
	HT_H_PRESET,
	HT_H_SURROUND,
	HT_H_BASS,
	HT_H_MIDS,
	HT_H_TREBLE,
	HT_H_DEMO,
	HT_MT_REC,
	HT_MT_PLAY,
	HT_MT_PAUSED,
	HT_MT_READY,
	HT_MT_UNMUTE,
	HT_H_MIC_AUTO,
	HT_H_DEMO_ON,
	HT_NO_PRESETS,
	HT_D_FLAT,
	HT_D_CUSTOM,
	HT_RECORDING,
	HT_PLAYING,
	HT_PAUSED,
	HT_CLIP,
	HT_OFF,
	HT_ON,
	HT_AUTO,
	HT_EVEN,
	HT_V_MUTED,
	HT_V_READY,
	HT_GAME,
	HT_CHAT,
	HT_SEC,
	HT_PLAY,
	HT_FLAT,
	HT_CUSTOM,
	HT_HEADSET,
	HT_NO_HEADSET,
	HT_MIC_ON,
	HT_MIC_MUTED,
	HT_REC,
	HT_BADGE,
	HT_COUNT
};

static const char *const HT_TEXT[HT_LANGS][HT_COUNT] = {
	{ /* EN */
		"BALANCE",
		"VOLUME",
		"SIDETONE",
		"MIC VOLUME",
		"NOISE GATE",
		"TEST TONE",
		"TEAM VOL",
		"TEAM CH",
		"MIC TEST",
		"PRESET",
		"SURROUND",
		"BASS",
		"MIDS",
		"TREBLE",
		"SURROUND DEMO",
		"< MORE GAME            MORE CHAT >",
		"EVERYTHING YOU HEAR",
		"YOUR OWN VOICE IN YOUR EARS",
		"HOW LOUD TEAMMATES HEAR YOU",
		"HIGHER CUTS MORE BACKGROUND NOISE",
		"A STEADY BEEP TO CHECK YOUR EARS",
		"TEAM CHAT VOLUME",
		"TEAM CHAT CHANNEL",
		"> RECORD THEN TRY NOISE GATE ON IT",
		"EQUALIZER FOR EVERYTHING YOU HEAR",
		"GAME 5.1 SOUND AROUND YOUR HEAD",
		"MORE OR LESS THUMP AND RUMBLE",
		"MORE OR LESS VOICE AND BODY",
		"MORE OR LESS SPARKLE AND CRUNCH",
		"> PLAY A 40 SECOND SURROUND SAMPLE",
		"TALK NOW.   > PLAY IT   < DISCARD",
		"THIS IS YOU.   > PAUSE   < DISCARD",
		"> PLAY ON               < DISCARD",
		"> PLAY AGAIN            < DISCARD",
		"TAP SHARE TO UNMUTE FIRST",
		"AUTO: KEEPS YOUR VOICE AT ONE LEVEL",
		"GO UP TO FLIP SURROUND.  > STOPS IT",
		"NO PRESETS INSTALLED",
		"THE GAME AS IT WAS MIXED. NO CHANGE",
		"YOUR OWN SOUND: SET THE ROWS BELOW",
		"RECORDING",
		"PLAYING",
		"PAUSED",
		"YOUR CLIP",
		"OFF",
		"ON",
		"AUTO",
		"EVEN",
		"MUTED",
		"READY",
		"GAME",
		"CHAT",
		" SEC",
		"PLAY",
		"FLAT",
		"CUSTOM",
		"HEADSET",
		"NO HEADSET",
		"MIC ON",
		"MIC MUTED",
		"REC",
		"MUTED",
	},
	{ /* ES */
		"BALANCE",
		"VOLUMEN",
		"TU VOZ",
		"VOL. MICRO",
		"ANTIRRUIDO",
		"TONO PRUEBA",
		"VOL. EQUIPO",
		"CAN. EQUIPO",
		"PROBAR MIC",
		"PREAJUSTE",
		"ENVOLVENTE",
		"GRAVES",
		"MEDIOS",
		"AGUDOS",
		"DEMO ENVOLV.",
		"< M\202S JUEGO             M\202S CHAT >", /* < MÁS JUEGO             MÁS CHAT > */
		"TODO LO QUE OYES",
		"TU PROPIA VOZ EN TUS O\210DOS", /* TU PROPIA VOZ EN TUS OÍDOS */
		"CON QU\206 VOLUMEN TE OYE TU EQUIPO", /* CON QUÉ VOLUMEN TE OYE TU EQUIPO */
		"M\202S ALTO CORTA M\202S RUIDO DE FONDO", /* MÁS ALTO CORTA MÁS RUIDO DE FONDO */
		"UN PITIDO FIJO PARA PROBAR EL AUDIO",
		"VOLUMEN DEL CHAT DE EQUIPO",
		"CANAL DEL CHAT DE EQUIPO",
		"> GRABAR Y PROBAR EL ANTIRRUIDO",
		"ECUALIZADOR DE TODO LO QUE OYES",
		"SONIDO 5.1 DEL JUEGO A TU ALREDEDOR",
		"M\202S O MENOS GOLPE Y RETUMBO", /* MÁS O MENOS GOLPE Y RETUMBO */
		"M\202S O MENOS VOZ Y CUERPO", /* MÁS O MENOS VOZ Y CUERPO */
		"M\202S O MENOS BRILLO Y DETALLE", /* MÁS O MENOS BRILLO Y DETALLE */
		"> O\210R 40 SEGUNDOS DE ENVOLVENTE", /* > OÍR 40 SEGUNDOS DE ENVOLVENTE */
		"HABLA.  > ESCUCHAR  < DESCARTAR",
		"ERES T\214.  > PAUSA  < DESCARTAR", /* ERES TÚ.  > PAUSA  < DESCARTAR */
		"> CONTINUAR            < DESCARTAR",
		"> REPETIR              < DESCARTAR",
		"PULSA SHARE PARA ACTIVAR EL MICRO",
		"AUTO: MANTIENE TU VOZ A UN NIVEL",
		"SUBE Y CAMBIA ENVOLVENTE.  > PARAR",
		"NO HAY PREAJUSTES INSTALADOS",
		"EL JUEGO TAL CUAL. SIN CAMBIOS",
		"TU SONIDO: AJUSTA LAS FILAS DE ABAJO",
		"GRABANDO",
		"SONANDO",
		"EN PAUSA",
		"TU CLIP",
		"NO",
		"S\210", /* SÍ */
		"AUTO",
		"IGUAL",
		"MUDO",
		"LISTO",
		"JUEGO",
		"CHAT",
		" SEG",
		"REPRODUCIR",
		"NEUTRO",
		"PERSONALIZADO",
		"AURICULARES",
		"SIN AURICULARES",
		"MIC ACTIVO",
		"MIC MUDO",
		"GRABANDO",
		"MUDO",
	},
	{ /* PT */
		"BALAN\222O", /* BALANÇO */
		"VOLUME",
		"A SUA VOZ",
		"VOL. MICRO",
		"ANTIRRU\210DO", /* ANTIRRUÍDO */
		"TOM TESTE",
		"VOL. EQUIPA",
		"CAN. EQUIPA",
		"TESTAR MIC",
		"EQUALIZ.",
		"SURROUND",
		"GRAVES",
		"M\206DIOS", /* MÉDIOS */
		"AGUDOS",
		"DEMO SURROUND",
		"< MAIS JOGO            MAIS CHAT >",
		"TUDO O QUE OUVE",
		"A SUA VOZ NOS AUSCULTADORES",
		"VOLUME COM QUE A EQUIPA O OUVE",
		"MAIS ALTO CORTA MAIS RU\210DO DE FUNDO", /* MAIS ALTO CORTA MAIS RUÍDO DE FUNDO */
		"UM SOM CONT\210NUO PARA TESTAR O \202UDIO", /* UM SOM CONTÍNUO PARA TESTAR O ÁUDIO */
		"VOLUME DO CHAT DE EQUIPA",
		"CANAL DO CHAT DE EQUIPA",
		"> GRAVAR E TESTAR O ANTIRRU\210DO", /* > GRAVAR E TESTAR O ANTIRRUÍDO */
		"EQUALIZADOR DE TUDO O QUE OUVE",
		"SOM 5.1 DO JOGO \203 SUA VOLTA", /* SOM 5.1 DO JOGO À SUA VOLTA */
		"MAIS OU MENOS IMPACTO E PESO",
		"MAIS OU MENOS VOZ E CORPO",
		"MAIS OU MENOS BRILHO E DETALHE",
		"> OUVIR 40 SEGUNDOS DE SURROUND",
		"FALE.  > OUVIR  < DESCARTAR",
		"\206 A SUA VOZ.  > PAUSA  < DESCARTAR", /* É A SUA VOZ.  > PAUSA  < DESCARTAR */
		"> CONTINUAR            < DESCARTAR",
		"> REPETIR              < DESCARTAR",
		"PRIMA SHARE PARA ATIVAR O MICROFONE",
		"AUTO: MANT\206M A VOZ NUM S\211 N\210VEL", /* AUTO: MANTÉM A VOZ NUM SÓ NÍVEL */
		"SUBA E MUDE O SURROUND.  > PARAR",
		"SEM PREDEFINI\222\212ES INSTALADAS", /* SEM PREDEFINIÇÕES INSTALADAS */
		"O JOGO TAL COMO \206. SEM ALTERA\222\212ES", /* O JOGO TAL COMO É. SEM ALTERAÇÕES */
		"O SEU SOM: AJUSTE AS LINHAS ABAIXO",
		"A GRAVAR",
		"A TOCAR",
		"EM PAUSA",
		"O SEU CLIP",
		"N\204O", /* NÃO */
		"SIM",
		"AUTO",
		"IGUAL",
		"MUDO",
		"PRONTO",
		"JOGO",
		"CHAT",
		" SEG",
		"REPRODUZIR",
		"NEUTRO",
		"PERSONALIZADO",
		"AUSCULTADORES",
		"SEM AUSCULTADORES",
		"MIC ATIVO",
		"MIC MUDO",
		"A GRAVAR",
		"MUDO",
	},
	{ /* FR */
		"BALANCE",
		"VOLUME",
		"RETOUR VOIX",
		"VOL. MICRO",
		"ANTIBRUIT",
		"SON DE TEST",
		"VOL. \206QUIPE", /* VOL. ÉQUIPE */
		"CAN. \206QUIPE", /* CAN. ÉQUIPE */
		"TEST MICRO",
		"PR\206R\206GLAGE", /* PRÉRÉGLAGE */
		"SURROUND",
		"GRAVES",
		"M\206DIUMS", /* MÉDIUMS */
		"AIGUS",
		"D\206MO SURROUND", /* DÉMO SURROUND */
		"< PLUS DE JEU       PLUS DE CHAT >",
		"TOUT CE QUE VOUS ENTENDEZ",
		"VOTRE VOIX DANS VOS OREILLES",
		"VOLUME ENTENDU PAR VOTRE \206QUIPE", /* VOLUME ENTENDU PAR VOTRE ÉQUIPE */
		"PLUS HAUT\201 MOINS DE BRUIT DE FOND", /* PLUS HAUT, MOINS DE BRUIT DE FOND */
		"UN BIP CONTINU POUR TESTER LE SON",
		"VOLUME DU CHAT D\200\206QUIPE", /* VOLUME DU CHAT D'ÉQUIPE */
		"CANAL DU CHAT D\200\206QUIPE", /* CANAL DU CHAT D'ÉQUIPE */
		"> ENREGISTRER ET TESTER L\200ANTIBRUIT", /* > ENREGISTRER ET TESTER L'ANTIBRUIT */
		"\206GALISEUR POUR TOUT LE SON", /* ÉGALISEUR POUR TOUT LE SON */
		"LE SON 5.1 DU JEU AUTOUR DE VOUS",
		"PLUS OU MOINS DE BASSES PROFONDES",
		"PLUS OU MOINS DE VOIX ET DE CORPS",
		"PLUS OU MOINS DE BRILLANCE",
		"> \206COUTER 40 SECONDES DE SURROUND", /* > ÉCOUTER 40 SECONDES DE SURROUND */
		"PARLEZ.  > \206COUTER  < SUPPRIMER", /* PARLEZ.  > ÉCOUTER  < SUPPRIMER */
		"C\200EST VOUS.  > PAUSE  < SUPPRIMER", /* C'EST VOUS.  > PAUSE  < SUPPRIMER */
		"> REPRENDRE            < SUPPRIMER",
		"> R\206\206COUTER            < SUPPRIMER", /* > RÉÉCOUTER            < SUPPRIMER */
		"SHARE POUR R\206ACTIVER LE MICRO", /* SHARE POUR RÉACTIVER LE MICRO */
		"AUTO : VOIX \203 NIVEAU CONSTANT", /* AUTO : VOIX À NIVEAU CONSTANT */
		"EN HAUT : R\206GLER SURROUND.  > STOP", /* EN HAUT : RÉGLER SURROUND.  > STOP */
		"AUCUN PR\206R\206GLAGE INSTALL\206", /* AUCUN PRÉRÉGLAGE INSTALLÉ */
		"LE JEU TEL QUEL. AUCUN CHANGEMENT",
		"VOTRE SON : R\206GLEZ CI-DESSOUS", /* VOTRE SON : RÉGLEZ CI-DESSOUS */
		"ENREGISTRE",
		"LECTURE",
		"EN PAUSE",
		"VOTRE CLIP",
		"NON",
		"OUI",
		"AUTO",
		"\206GAL", /* ÉGAL */
		"MUET",
		"PR\207T", /* PRÊT */
		"JEU",
		"CHAT",
		" SEC",
		"LIRE",
		"NEUTRE",
		"PERSONNALIS\206", /* PERSONNALISÉ */
		"CASQUE",
		"PAS DE CASQUE",
		"MIC ACTIV\206", /* MIC ACTIVÉ */
		"MIC COUP\206", /* MIC COUPÉ */
		"ENREG.",
		"MUET",
	},
	{ /* RU */
		"\226A\235AHC", /* БАЛАНС */
		"\227POMKOCT\245", /* ГРОМКОСТЬ */
		"CBO\234 \227O\235OC", /* СВОЙ ГОЛОС */
		"M\233KPO\240OH", /* МИКРОФОН */
		"\242\237MO\230AB", /* ШУМОДАВ */
		"TECT \232B\237KA", /* ТЕСТ ЗВУКА */
		"\227POMK. KOM.", /* ГРОМК. КОМ. */
		"KAHA\235 KOM.", /* КАНАЛ КОМ. */
		"TECT M\233KP.", /* ТЕСТ МИКР. */
		"\236PECET", /* ПРЕСЕТ */
		"O\226\243EM. \232B\237K", /* ОБЪЕМ. ЗВУК */
		"H\233\232K\233E", /* НИЗКИЕ */
		"CPE\230H\233E", /* СРЕДНИЕ */
		"B\244COK\233E", /* ВЫСОКИЕ */
		"\230EMO 5.1", /* ДЕМО 5.1 */
		"< \226O\235\245\242E \233\227P\244        \226O\235\245\242E \241ATA >", /* < БОЛЬШЕ ИГРЫ        БОЛЬШЕ ЧАТА > */
		"BCE\201 \241TO B\244 C\235\244\242\233TE", /* ВСЕ, ЧТО ВЫ СЛЫШИТЕ */
		"BA\242 \227O\235OC B BA\242\233X HA\237\242H\233KAX", /* ВАШ ГОЛОС В ВАШИХ НАУШНИКАХ */
		"HACKO\235\245KO \227POMKO BAC C\235\244\242\233T KOMAH\230A", /* НАСКОЛЬКО ГРОМКО ВАС СЛЫШИТ КОМАНДА */
		"\241EM B\244\242E\201 TEM MEH\245\242E \240OHOBO\227O \242\237MA", /* ЧЕМ ВЫШЕ, ТЕМ МЕНЬШЕ ФОНОВОГО ШУМА */
		"\230\235\233HH\244\234 C\233\227HA\235 \230\235\250 \236POBEPK\233 \232B\237KA", /* ДЛИННЫЙ СИГНАЛ ДЛЯ ПРОВЕРКИ ЗВУКА */
		"\227POMKOCT\245 \241ATA KOMAH\230\244", /* ГРОМКОСТЬ ЧАТА КОМАНДЫ */
		"KAHA\235 \241ATA KOMAH\230\244", /* КАНАЛ ЧАТА КОМАНДЫ */
		"> \232A\236\233CAT\245 \233 \236POBEP\233T\245 \242\237MO\230AB", /* > ЗАПИСАТЬ И ПРОВЕРИТЬ ШУМОДАВ */
		"\246KBA\235A\234\232EP \230\235\250 BCE\227O \232B\237KA", /* ЭКВАЛАЙЗЕР ДЛЯ ВСЕГО ЗВУКА */
		"\232B\237K \233\227P\244 5.1 BOKP\237\227 BAC", /* ЗВУК ИГРЫ 5.1 ВОКРУГ ВАС */
		"\226O\235\245\242E \233\235\233 MEH\245\242E \237\230APA \233 \227\237\235A", /* БОЛЬШЕ ИЛИ МЕНЬШЕ УДАРА И ГУЛА */
		"\226O\235\245\242E \233\235\233 MEH\245\242E \227O\235OCA \233 \236\235OTHOCT\233", /* БОЛЬШЕ ИЛИ МЕНЬШЕ ГОЛОСА И ПЛОТНОСТИ */
		"\226O\235\245\242E \233\235\233 MEH\245\242E \250PKOCT\233 \233 \230ETA\235E\234", /* БОЛЬШЕ ИЛИ МЕНЬШЕ ЯРКОСТИ И ДЕТАЛЕЙ */
		"> 40 CEK\237H\230 O\226\243EMHO\227O \232B\237KA", /* > 40 СЕКУНД ОБЪЕМНОГО ЗВУКА */
		"\227OBOP\233TE.  > C\235\237\242AT\245  < \237\230A\235\233T\245", /* ГОВОРИТЕ.  > СЛУШАТЬ  < УДАЛИТЬ */
		"\246TO B\244.  > \236A\237\232A  < \237\230A\235\233T\245", /* ЭТО ВЫ.  > ПАУЗА  < УДАЛИТЬ */
		"> \236PO\230O\235\231\233T\245             < \237\230A\235\233T\245", /* > ПРОДОЛЖИТЬ             < УДАЛИТЬ */
		"> \236OBTOP\233T\245              < \237\230A\235\233T\245", /* > ПОВТОРИТЬ              < УДАЛИТЬ */
		"HA\231M\233TE SHARE\201 \241TO\226\244 BK\235\247\241\233T\245 M\233KP.", /* НАЖМИТЕ SHARE, ЧТОБЫ ВКЛЮЧИТЬ МИКР. */
		"ABTO: \227O\235OC HA O\230HOM \237POBHE", /* АВТО: ГОЛОС НА ОДНОМ УРОВНЕ */
		"B\244\242E: O\226\243EMH\244\234 \232B\237K.  > CTO\236", /* ВЫШЕ: ОБЪЕМНЫЙ ЗВУК.  > СТОП */
		"\236PECET\244 HE \237CTAHOB\235EH\244", /* ПРЕСЕТЫ НЕ УСТАНОВЛЕНЫ */
		"\232B\237K \233\227P\244 \226E\232 \233\232MEHEH\233\234", /* ЗВУК ИГРЫ БЕЗ ИЗМЕНЕНИЙ */
		"CBO\234 \232B\237K: HACTPO\234TE CTPOK\233 H\233\231E", /* СВОЙ ЗВУК: НАСТРОЙТЕ СТРОКИ НИЖЕ */
		"\232A\236\233C\245", /* ЗАПИСЬ */
		"\233\227PAET", /* ИГРАЕТ */
		"\236A\237\232A", /* ПАУЗА */
		"BA\242A \232A\236\233C\245", /* ВАША ЗАПИСЬ */
		"B\244K\235", /* ВЫКЛ */
		"BK\235", /* ВКЛ */
		"ABTO", /* АВТО */
		"POBHO", /* РОВНО */
		"B\244K\235", /* ВЫКЛ */
		"\227OTOB", /* ГОТОВ */
		"\233\227PA", /* ИГРА */
		"\241AT", /* ЧАТ */
		" CEK", /*  СЕК */
		"BK\235\247\241\233T\245", /* ВКЛЮЧИТЬ */
		"POBH\244\234", /* РОВНЫЙ */
		"CBO\234", /* СВОЙ */
		"\227APH\233T\237PA", /* ГАРНИТУРА */
		"HET \227APH\233T\237P\244", /* НЕТ ГАРНИТУРЫ */
		"M\233K. BK\235", /* МИК. ВКЛ */
		"M\233K. B\244K\235", /* МИК. ВЫКЛ */
		"\232A\236\233C\245", /* ЗАПИСЬ */
		"M\237T", /* МУТ */
	},
	{ /* PL */
		"BALANS",
		"G\225O\217NO\217\216", /* GŁOŚNOŚĆ */
		"W\225ASNY G\225OS", /* WŁASNY GŁOS */
		"G\225O\217N. MIK.", /* GŁOŚN. MIK. */
		"ODSZUMIANIE",
		"TON TESTOWY",
		"G\225OS EKIPY", /* GŁOS EKIPY */
		"KANA\225 EKIPY", /* KANAŁ EKIPY */
		"TEST MIK.",
		"PRESET",
		"SURROUND",
		"NISKIE",
		"\217REDNIE", /* ŚREDNIE */
		"WYSOKIE",
		"DEMO SURROUND",
		"< WI\224CEJ GRY        WI\224CEJ CZATU >", /* < WIĘCEJ GRY        WIĘCEJ CZATU > */
		"WSZYSTKO\201 CO S\225YSZYSZ", /* WSZYSTKO, CO SŁYSZYSZ */
		"TW\211J G\225OS W TWOICH S\225UCHAWKACH", /* TWÓJ GŁOS W TWOICH SŁUCHAWKACH */
		"JAK G\225O\217NO S\225YSZY CI\224 EKIPA", /* JAK GŁOŚNO SŁYSZY CIĘ EKIPA */
		"IM WY\221EJ\201 TYM MNIEJ SZUMU Z T\225A", /* IM WYŻEJ, TYM MNIEJ SZUMU Z TŁA */
		"STA\225Y SYGNA\225 DO SPRAWDZENIA D\220WI\224KU", /* STAŁY SYGNAŁ DO SPRAWDZENIA DŹWIĘKU */
		"G\225O\217NO\217\216 CZATU EKIPY", /* GŁOŚNOŚĆ CZATU EKIPY */
		"KANA\225 CZATU EKIPY", /* KANAŁ CZATU EKIPY */
		"> NAGRAJ I WYPR\211BUJ ODSZUMIANIE", /* > NAGRAJ I WYPRÓBUJ ODSZUMIANIE */
		"KOREKTOR CA\225EGO D\220WI\224KU", /* KOREKTOR CAŁEGO DŹWIĘKU */
		"D\220WI\224K 5.1 GRY WOK\211\225 CIEBIE", /* DŹWIĘK 5.1 GRY WOKÓŁ CIEBIE */
		"WI\224CEJ LUB MNIEJ UDERZENIA I G\225\224BI", /* WIĘCEJ LUB MNIEJ UDERZENIA I GŁĘBI */
		"WI\224CEJ LUB MNIEJ G\225OSU I PE\225NI", /* WIĘCEJ LUB MNIEJ GŁOSU I PEŁNI */
		"WI\224CEJ LUB MNIEJ BLASKU I DETALI", /* WIĘCEJ LUB MNIEJ BLASKU I DETALI */
		"> ODTW\211RZ 40 SEKUND SURROUND", /* > ODTWÓRZ 40 SEKUND SURROUND */
		"M\211W.  > ODTW\211RZ  < ODRZU\216", /* MÓW.  > ODTWÓRZ  < ODRZUĆ */
		"TO TY.  > PAUZA  < ODRZU\216", /* TO TY.  > PAUZA  < ODRZUĆ */
		"> WZN\211W                   < ODRZU\216", /* > WZNÓW                   < ODRZUĆ */
		"> ODTW\211RZ PONOWNIE        < ODRZU\216", /* > ODTWÓRZ PONOWNIE        < ODRZUĆ */
		"NACI\217NIJ SHARE\201 BY W\225\223CZY\216 MIKROFON", /* NACIŚNIJ SHARE, BY WŁĄCZYĆ MIKROFON */
		"AUTO: G\225OS NA STA\225YM POZIOMIE", /* AUTO: GŁOS NA STAŁYM POZIOMIE */
		"WY\221EJ ZMIENISZ SURROUND.  > STOP", /* WYŻEJ ZMIENISZ SURROUND.  > STOP */
		"BRAK ZAINSTALOWANYCH PRESET\211W", /* BRAK ZAINSTALOWANYCH PRESETÓW */
		"D\220WI\224K GRY BEZ ZMIAN", /* DŹWIĘK GRY BEZ ZMIAN */
		"TW\211J D\220WI\224K: USTAW WIERSZE PONI\221EJ", /* TWÓJ DŹWIĘK: USTAW WIERSZE PONIŻEJ */
		"NAGRYWANIE",
		"ODTWARZANIE",
		"PAUZA",
		"TW\211J KLIP", /* TWÓJ KLIP */
		"WY\225.", /* WYŁ. */
		"W\225.", /* WŁ. */
		"AUTO",
		"R\211WNO", /* RÓWNO */
		"WY\225.", /* WYŁ. */
		"GOTOWY",
		"GRA",
		"CZAT",
		" SEK",
		"ODTW\211RZ", /* ODTWÓRZ */
		"NEUTRALNY",
		"W\225ASNY", /* WŁASNY */
		"S\225UCHAWKI", /* SŁUCHAWKI */
		"BRAK S\225UCHAWEK", /* BRAK SŁUCHAWEK */
		"MIK. W\225.", /* MIK. WŁ. */
		"MIK. WY\225.", /* MIK. WYŁ. */
		"NAGR.",
		"CISZA",
	},
	{ /* DE */
		"BALANCE",
		"LAUTST\205RKE", /* LAUTSTÄRKE */
		"MITH\213REN", /* MITHÖREN */
		"MIKROFON",
		"NOISE GATE",
		"TESTTON",
		"TEAM-VOL.",
		"TEAM-KANAL",
		"MIKROTEST",
		"PROFIL",
		"SURROUND",
		"B\205SSE", /* BÄSSE */
		"MITTEN",
		"H\213HEN", /* HÖHEN */
		"SURROUND-DEMO",
		"< MEHR SPIEL           MEHR CHAT >",
		"ALLES\201 WAS DU H\213RST", /* ALLES, WAS DU HÖRST */
		"DEINE EIGENE STIMME IM OHR",
		"WIE LAUT DICH DEIN TEAM H\213RT", /* WIE LAUT DICH DEIN TEAM HÖRT */
		"H\213HER FILTERT MEHR NEBENGER\205USCHE", /* HÖHER FILTERT MEHR NEBENGERÄUSCHE */
		"EIN DAUERTON ZUM PR\215FEN DES TONS", /* EIN DAUERTON ZUM PRÜFEN DES TONS */
		"LAUTST\205RKE DES TEAM-CHATS", /* LAUTSTÄRKE DES TEAM-CHATS */
		"KANAL DES TEAM-CHATS",
		"> AUFNEHMEN UND NOISE GATE TESTEN",
		"EQUALIZER F\215R DEN GESAMTEN TON", /* EQUALIZER FÜR DEN GESAMTEN TON */
		"5.1-TON DES SPIELS UM DICH HERUM",
		"MEHR ODER WENIGER WUMMS UND TIEFE",
		"MEHR ODER WENIGER STIMME UND F\215LLE", /* MEHR ODER WENIGER STIMME UND FÜLLE */
		"MEHR ODER WENIGER GLANZ UND DETAILS",
		"> 40 SEKUNDEN SURROUND ANH\213REN", /* > 40 SEKUNDEN SURROUND ANHÖREN */
		"SPRICH.  > ANH\213REN  < VERWERFEN", /* SPRICH.  > ANHÖREN  < VERWERFEN */
		"DAS BIST DU.  > PAUSE  < VERWERFEN",
		"> WEITER               < VERWERFEN",
		"> NOCHMAL              < VERWERFEN",
		"MIKRO ERST MIT SHARE EINSCHALTEN",
		"AUTO: H\205LT DEINE STIMME GLEICH LAUT", /* AUTO: HÄLT DEINE STIMME GLEICH LAUT */
		"OBEN SURROUND UMSCHALTEN.  > STOPP",
		"KEINE KLANGPROFILE INSTALLIERT",
		"DAS SPIEL IM ORIGINAL. UNVER\205NDERT", /* DAS SPIEL IM ORIGINAL. UNVERÄNDERT */
		"DEIN KLANG: STELL IHN UNTEN EIN",
		"AUFNAHME",
		"WIEDERGABE",
		"PAUSE",
		"DEIN CLIP",
		"AUS",
		"AN",
		"AUTO",
		"GLEICH",
		"STUMM",
		"BEREIT",
		"SPIEL",
		"CHAT",
		" SEK",
		"ABSPIELEN",
		"NEUTRAL",
		"EIGENES",
		"HEADSET",
		"KEIN HEADSET",
		"MIC AN",
		"MIC STUMM",
		"AUFN.",
		"STUMM",
	},
	{ /* ZH: codes written by scripts/gen_cjk.py from the comments (hud_cjk.h) */
		"\300\276\301\216", /* 平衡 */
		"\301\255\301\246", /* 音量 */
		"\300\213\301\255", /* 侧音 */
		"\301\263\300\220\301\261\301\255\301\246", /* 麦克风音量 */
		"\301\251\300\252", /* 降噪 */
		"\300\354\301\222\301\255", /* 测试音 */
		"\301\250\300\210\301\255\301\246", /* 队伍音量 */
		"\301\250\300\210\301\260\301\242", /* 队伍频道 */
		"\301\263\300\220\301\261\300\354\301\222", /* 麦克风测试 */
		"\301\257\301\221", /* 预设 */
		"\300\362\301\200\300\260", /* 环绕声 */
		"\300\211\301\255", /* 低音 */
		"\300\204\301\255", /* 中音 */
		"\301\262\301\255", /* 高音 */
		"\300\362\301\200\300\260\300\357\300\370", /* 环绕声演示 */
		"< \300\355\300\307\300\336\300\263          \301\210\300\264\300\336\300\263 >", /* < 游戏更大          聊天更大 > */
		"\300\306\300\246\300\232\300\364\300\311\300\337\300\260\301\255", /* 您听到的所有声音 */
		"\300\255\301\207\300\341\300\204\300\246\300\232\301\213\300\274\300\364\300\260\301\255", /* 在耳机中听到自己的声音 */
		"\301\250\300\236\300\246\300\232\300\306\300\364\301\255\301\246", /* 队友听到您的音量 */
		"\301\231\301\262\201 \301\234\300\356\300\364\301\211\300\334\300\252\301\255\301\231\300\262", /* 越高, 过滤的背景噪音越多 */
		"\300\363\300\316\301\204\300\364\300\260\301\255\300\347\300\345\301\207\300\341", /* 用持续的声音检查耳机 */
		"\301\250\300\210\301\210\300\264\300\364\301\255\301\246", /* 队伍聊天的音量 */
		"\301\250\300\210\301\210\300\264\300\364\301\260\301\242", /* 队伍聊天的频道 */
		"> \300\303\301\255\201 \300\360\300\242\300\354\301\222\301\251\300\252", /* > 录音, 然后测试降噪 */
		"\301\227\300\327\300\306\300\246\300\232\300\364\300\311\300\337\300\260\301\255", /* 调整您听到的所有声音 */
		"\300\355\300\307\300\364 5.1 \300\260\301\255\300\362\301\200\300\253\300\250", /* 游戏的 5.1 声音环绕四周 */
		"\300\257\300\301\300\310\300\226\300\300\300\211\301\255", /* 增强或减弱低音 */
		"\300\257\300\301\300\310\300\226\300\300\300\207\300\260", /* 增强或减弱人声 */
		"\300\257\300\301\300\310\300\226\300\300\301\262\301\255\300\377\301\214", /* 增强或减弱高音细节 */
		"> \300\324\300\326 40 \300\371\300\362\301\200\300\260\300\357\300\370", /* > 播放 40 秒环绕声演示 */
		"\301\225\301\224\301\223.  > \300\324\300\326  < \300\231\301\252", /* 请说话.  > 播放  < 删除 */
		"\301\236\300\333\300\306\300\364\300\260\301\255.  > \300\335\300\216  < \300\231\301\252", /* 这是您的声音.  > 暂停  < 删除 */
		"> \301\202\301\204\300\324\300\326            < \300\231\301\252", /* > 继续播放            < 删除 */
		"> \301\245\300\331\300\324\300\326            < \300\231\301\252", /* > 重新播放            < 删除 */
		"\301\225\300\217\300\317 SHARE \300\277\300\247\301\263\300\220\301\261", /* 请先按 SHARE 开启麦克风 */
		"\301\213\300\234: \300\212\300\306\300\364\301\255\301\246\300\214\300\316\300\373\300\270", /* 自动: 使您的音量保持稳定 */
		"\300\243\300\201\300\240\300\230\300\320\300\362\301\200\300\260.  > \300\216\300\350", /* 向上可切换环绕声.  > 停止 */
		"\300\352\300\337\300\267\301\220\301\257\301\221", /* 没有安装预设 */
		"\300\355\300\307\300\235\300\342\300\364\300\260\301\255\201 \300\352\300\337\300\336\300\325", /* 游戏原来的声音, 没有更改 */
		"\300\306\300\364\300\260\301\255: \301\225\301\227\300\327\300\202\301\254\300\364\301\256\300\366", /* 您的声音: 请调整下面的项目 */
		"\300\303\301\255\300\204", /* 录音中 */
		"\300\324\300\326\300\204", /* 播放中 */
		"\300\275\300\335\300\216", /* 已暂停 */
		"\300\306\300\364\300\303\301\255", /* 您的录音 */
		"\300\224", /* 关 */
		"\300\277", /* 开 */
		"\301\213\300\234", /* 自动 */
		"\300\276\301\216", /* 平衡 */
		"\301\253\301\255", /* 静音 */
		"\300\273\301\203", /* 就绪 */
		"\300\355\300\307", /* 游戏 */
		"\301\210\300\264", /* 聊天 */
		" \300\371", /*  秒 */
		"\300\324\300\326", /* 播放 */
		"\300\346\300\225", /* 标准 */
		"\301\213\300\270\300\205", /* 自定义 */
		"\301\207\300\341", /* 耳机 */
		"\300\352\300\337\301\207\300\341", /* 没有耳机 */
		"\301\263\300\220\301\261\300\277", /* 麦克风开 */
		"\301\263\300\220\301\261\300\224", /* 麦克风关 */
		"\300\303\301\255", /* 录音 */
		"\301\253\301\255", /* 静音 */
	},
	{ /* DA */
		"BALANCE",
		"LYDSTYRKE",
		"MEDH\264R", /* MEDHØR */
		"MIKROFON",
		"ST\264JFILTER", /* STØJFILTER */
		"TESTTONE",
		"HOLD-VOL.",
		"HOLDKANAL",
		"MIK.-TEST",
		"PROFIL",
		"SURROUND",
		"BAS",
		"MELLEM",
		"DISKANT",
		"SURROUND-DEMO",
		"< MERE SPIL            MERE CHAT >",
		"ALT HVAD DU H\264RER", /* ALT HVAD DU HØRER */
		"DIN EGEN STEMME I DINE \264RER", /* DIN EGEN STEMME I DINE ØRER */
		"HVOR H\264JT DIT HOLD H\264RER DIG", /* HVOR HØJT DIT HOLD HØRER DIG */
		"H\264JERE FJERNER MERE BAGGRUNDSST\264J", /* HØJERE FJERNER MERE BAGGRUNDSSTØJ */
		"EN FAST TONE TIL AT TESTE LYDEN",
		"LYDSTYRKE FOR HOLDCHAT",
		"KANAL FOR HOLDCHAT",
		"> OPTAG OG PR\264V ST\264JFILTERET", /* > OPTAG OG PRØV STØJFILTERET */
		"EQUALIZER FOR ALT HVAD DU H\264RER", /* EQUALIZER FOR ALT HVAD DU HØRER */
		"SPILLETS 5.1-LYD OMKRING DIG",
		"MERE ELLER MINDRE TRYK OG DYBDE",
		"MERE ELLER MINDRE STEMME OG FYLDE",
		"MERE ELLER MINDRE GLANS OG DETALJER",
		"> AFSPIL 40 SEKUNDERS SURROUND",
		"TAL NU.   > AFSPIL   < KASSER",
		"DET ER DIG.   > PAUSE   < KASSER",
		"> FORTS\263T                < KASSER", /* > FORTSÆT                < KASSER */
		"> AFSPIL IGEN            < KASSER",
		"TRYK P\265 SHARE FOR AT SL\265 MIK. TIL", /* TRYK PÅ SHARE FOR AT SLÅ MIK. TIL */
		"AUTO: HOLDER STEMMEN P\265 ET NIVEAU", /* AUTO: HOLDER STEMMEN PÅ ET NIVEAU */
		"SKIFT SURROUND OVENFOR.  > STOP",
		"INGEN LYDPROFILER INSTALLERET",
		"SPILLET SOM DET ER MIXET. U\263NDRET", /* SPILLET SOM DET ER MIXET. UÆNDRET */
		"DIN EGEN LYD: INDSTIL HERUNDER",
		"OPTAGER",
		"AFSPILLER",
		"PAUSE",
		"DIT KLIP",
		"FRA",
		"TIL",
		"AUTO",
		"LIGE",
		"LYDL\264S", /* LYDLØS */
		"KLAR",
		"SPIL",
		"CHAT",
		" SEK",
		"AFSPIL",
		"NEUTRAL",
		"TILPASSET",
		"HEADSET",
		"INTET HEADSET",
		"MIK. TIL",
		"MIK. FRA",
		"OPT.",
		"STUM",
	},
};

#endif
