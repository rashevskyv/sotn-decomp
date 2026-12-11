"""Hand-made Spanish for the dialogue boxes (this project's own translation).

es_build.py times these texts on the native US box: "\\n" breaks a line (long lines
wrap on their own), "||" splits the text where the native box runs other script ops
between two parts (a change of speaker, a pause with a sound).

PS1: boxes where the US PS1 line says something else than the PSP script, so the
subtitle follows the voice. The other boxes take the PSP Spanish text.
"""

# (yaml path under assets/, {box: text})
PS1 = {
    "st/no4/cutscene_data_ferryman_right_psx.yaml": {
        0: "Os guiaré al encuentro\nde vuestro destino.",
    },
    "st/no4/cutscene_data_ferryman_left_psx.yaml": {
        0: "Os llevaré a un lugar\nque quizá os resulte\ninteresante.",
    },
    "st/dai/cutscene_script_psx.yaml": {
        0: "¿Habéis encontrado\na Richter?",
        1: "No sé si es el que\nbuscáis, pero he\nhallado a un Belmont...",
        2: "¿De verdad?\n¡Entonces está aquí!",
        3: "Pero aquel Belmont\nservía al enemigo.\nEra el señor de\nesta fortaleza...",
        4: "¡Eso no puede ser!\n¡Os equivocáis!\nYo... ¡debo irme!",
    },
    "st/rcen/cutscene_script_psx.yaml": {
        4: "Has hecho bien en\nllegar tan lejos.\nNo esperaba menos del\nhijo de nuestro Amo.",
        6: "Sí. Soy el sacerdote\noscuro llamado Shaft.\nEste mundo debe ser\npurificado en la\nforja del caos.||¿Así que tú eres\nese tal Shaft?",
        7: "El mismo.",
        8: "¿Por qué has hecho\na Belmont señor de\neste castillo?",
        9: "Durante siglos, los\ncazavampiros han\nvencido al mal con\npoder sagrado. Pero\nsi dos cazavampiros\nlucharan entre sí...",
        10: "Pero el poder de\nBelmont es supremo\nentre los cazadores.\nNadie más podría\nderrotarlo.",
        11: "Exacto. Por eso\neliminé esa amenaza\nhaciéndolo señor de\neste castillo.",
        12: "Pero tu plan ha\nfracasado.",
        13: "¿Seguro?\nVeremos qué ocurre\ncuando destruya tu\ndébil lado humano.",
        2: "Pe... pero he logrado\nmi objetivo...\n¡El Conde Dracula\nvendrá a purificar\neste mundo corrupto\ncon las llamas\ndel caos!",
    },
    "st/top/cutscene_data.yaml": {
        1: "Gracias, Alucard,\npor salvar a Richter.",
        2: "¿¡Alucard!?\n¿El mismo Alucard\nque luchó junto a mi\nantepasado Trevor\nBelmont?...\n¡De eso hace más\nde 300 años!",
        3: "No hay tiempo para\ncharlas. ¿Está en ese\ncastillo quien te\ncontrolaba?",
    },
    "st/cen/cutscene_data.yaml": {
        3: "Así que era un\nBelmont, después\nde todo...",
        6: "Lo sé.\nBueno... tomad.\nLlevaos esto.",
        7: "¿Qué es esto?",
        9: "Gracias.\nEntonces, será mejor\nque reces por el alma\nde tu amigo.",
    },
    "boss/mar/cutscene_data.yaml": {
        2: "Entonces buscamos\nlo mismo. De momento\nconfiaré en vos.\nSoy Maria.\n¿Quién sois?",
        4: "No sois muy hablador,\npor lo que veo.\nQuizá volvamos a\nvernos, si vivís\ntanto. Adiós.",
    },
    "boss/rbo6/cutscene_script_father.yaml": {
        2: "Esperaba que no\nvolviéramos a vernos.\nNo puedo permitir que\nsalgas de aquí, padre.",
        6: "Dracula, en nombre\nde mi madre, volveré\na derrotarte.",
    },
    "boss/rbo6/cutscene_script_mother.yaml": {
        2: "Estás condenado desde\nque perdiste la\ncapacidad de amar.",
        3: "Ah... sarcasmo.\n\"¿De qué le sirve al\nhombre ganar el mundo\nentero si pierde\nsu alma?\"\nMateo 16:26, creo.",
    },
    "st/dre/cutscene_script_psx.yaml": {
        11: "Mejor que mueran antes\nque dejar que sumen\nmás pecados. Empieza\nmatando a ese de ahí.",
        15: "¿¡Qué dices!?\n¡Mátalos y dales\nla felicidad!",
        17: "Has roto mi hechizo.\nEso me gusta.",
        4: "¡Pero, madre!",
        6: "¡Madre! ¡No!...\n¡Por favor! ¡No!...",
        7: "¡Sí, Alucard! Mírame\nmorir y recuerda\nsiempre las últimas\npalabras que te digo...",
        9: "Debes despreciar a\nlos humanos. Han\nde ser tus presas.",
        21: "¡Criatura oscura!\nHuelo tu sangre.\nEres un vampiro...\n¿Acaso serás...?",
    },
    "st/no3/cutscene_data.yaml": {
        0: "¡Ah, Alucard!\n¿Qué te trae\npor aquí?",
        2: "Aún eres amigo de los\nmortales... No te pido\nque vuelvas con\nnosotros, pero exijo\nque ceses tu ataque.",
        3: "No lo haré.",
        4: "Lamentarás\nesas palabras...\nVolveremos a vernos.",
    },
    "st/lib/cutscene_data.yaml": {
        0: "Cuánto tiempo,\nanciano...",
        1: "Ah, sois vos,\nAmo Alucard.\n¿Qué necesitáis?",
        3: "Joven amo, no puedo\nayudar a quien se\nopone al Amo.",
    },
    "boss/bo5/cutscene_script_psx.yaml": {
        0: "Impresionante.\nSois muy fuerte.",
        1: ".........\n¿Qué es lo que quieres?\nNo has venido hasta\naquí para decirme eso.",
        2: "Tenéis razón.\n¿Conocéis el nombre\nde Richter Belmont?",
        3: "¿Del clan Belmont?\nClaro, pero...",
    },
    "st/nz0/cutscene_data.yaml": {
        0: "Volvemos a vernos,\nAlucard.",
        3: ".........\nEl castillo es un ser\nnacido del Caos.\nPuede adoptar muchas\nformas.",
        4: "Entonces no puedo\nfiarme de mis\nrecuerdos, ¿eh?\nBueno, haré lo que\npueda. Buena suerte.",
    },
    "st/st0/cutscene_script_psx.yaml": {
        0: "¡Muere, monstruo!\n¡No perteneces\na este mundo!",
        1: "No ha sido mi mano la\nque me ha devuelto\nla carne. Me han\nllamado los humanos\nque desean rendirme\ntributo.",
        2: "¿¡Tributo!?\n¡Robas las almas de\nlos hombres y los\nhaces tus esclavos!",
        3: "Quizá podría decirse\nlo mismo de todas\nlas religiones...",
        4: "¡Tus palabras están tan\nvacías como tu alma!\n¡La humanidad no\nnecesita un salvador\ncomo tú!",
        5: "¿Qué es un hombre?\n¡Un miserable montón\nde secretos!\nPero basta de charla...\n¡En guardia!",
    },
    "st/sel/us/cutscene_endings.yaml": {
        0: "La humanidad sigue\nluchando, pero es una\nlucha desesperada\npor sobrevivir.\n\nSupongo que eligió\nuna vida de combate\nporque era la única\nque conocía.\n\nComo tú, padre, eligió\nel camino de la\ndestrucción...\n\nAdiós, tierra natal.\nEstos ojos no volverán\na contemplar\ntu belleza.",
        26: "Gracias, Richter...\nQue te vaya bien.",
        27: "Y a vos,\nquerida dama.",
        31: "Ya veo...",
    },
}
