# AGENTS.md — Convenzioni di sviluppo C++

Queste regole si applicano al codice C++ del progetto. In caso di conflitto con requisiti espliciti del progetto o con vincoli tecnici delle librerie utilizzate, prevalgono i requisiti espliciti e la correttezza tecnica; segnala il conflitto invece di introdurre codice non valido.

## 1. Organizzazione delle classi

- Dichiarare prima i membri `private`, poi i membri `public`.
- All'interno di ciascuna sezione, dichiarare prima le variabili membro e poi i metodi.
- Le variabili membro devono avere il prefisso `m_` e devono essere indentate rispetto al margine della classe.
- Le dichiarazioni dei metodi devono iniziare all'inizio della riga, senza indentazione, come richiesto dallo stile del progetto.
- Usare `private:`, `protected:` e `public:` in modo esplicito. Non rendere pubblico un membro solo per comodità.

Esempio:

```cpp
class Example
{
    int m_value;

private:
void reset();

public:
int getValue() const;
};
```

## 2. Strutture e tipi

- Quando si dichiara una struttura, usare la forma `typedef struct NomeStruttura { ... } NomeStruttura;` se compatibile con il contesto C/C++ e con le API del progetto.
- Documentare ogni struttura con un commento Doxygen.
- Non introdurre typedef ridondanti se il tipo è già definito da una libreria o da un'interfaccia esterna.

Esempio:

```cpp
/**
 * @brief Contiene i dati di un elemento.
 */
typedef struct ElementData
{
    int id;
} ElementData;
```

## 3. Formattazione del codice

- Usare le parentesi graffe `{}` per tutti i blocchi `if`, `else`, `while`, `for`, `switch`, `try` e `catch`, anche quando contengono una sola istruzione.
- Posizionare la parentesi graffa di apertura sulla stessa riga della dichiarazione del costrutto di controllo o della funzione. Per classi, strutture e blocchi `case`, posizionarla su una nuova riga. La parentesi di chiusura deve essere allineata con l'inizio del costrutto.
- Non inserire spazi tra il nome di una funzione o di un costrutto di controllo e la parentesi tonda: `funzione()`, `if(condizione)`, `for(...)`.
- Non inserire spazi tra il nome di un array e le parentesi quadre: `buffer[indice]`.
- Le etichette `case` e `default` devono terminare con `:`; racchiudere il corpo di ciascun caso tra parentesi graffe quando serve a delimitare chiaramente il relativo ambito. Non aggiungere parentesi graffe attorno alle sole etichette, perché non costituiscono blocchi autonomi.

Esempio:

```cpp
if(condition){
    doSomething();
}
else{
    doSomethingElse();
}

switch(value){
    case 0:
    {
        handleZero();
        break;
    }
    default:
    {
        handleOther();
        break;
    }
}
```

## 4. Documentazione Doxygen

- Documentare con Doxygen tutte le funzioni e tutte le strutture dichiarate nel progetto.
- Per le funzioni, usare almeno `@brief`; aggiungere `@param` per i parametri e `@return` quando la funzione restituisce un valore.
- Per metodi che sovrascrivono un metodo virtuale, mantenere la documentazione utile e usare `@override` solo se previsto dalle convenzioni Doxygen del progetto.

Esempio:

```cpp
/**
 * @brief Restituisce il valore corrente.
 * @return Valore memorizzato.
 */
int getValue() const;
```

## 5. FLTK e FLUID

- Per le interfacce grafiche FLTK, mantenere il file sorgente FLUID `.fl` insieme al codice generato o integrato nel progetto.
- Creare o aggiornare il `.fl` quando si aggiungono o modificano finestre, widget o layout che devono essere modificabili con FLUID.
- Non generare un `.fl` fittizio per interfacce costruite intenzionalmente solo via codice: in quel caso documentare la scelta e mantenere il codice sorgente dell'interfaccia.
- Verificare che il progetto compili con la versione FLTK effettivamente utilizzata.

## 6. Modifiche al progetto

- Prima di modificare il codice esistente, verificare struttura, convenzioni e dipendenze del progetto.
- Applicare queste regole in modo coerente ai file modificati; evitare riformattazioni massive non richieste.
- Non cambiare API pubbliche, comportamento, formati persistenti o configurazioni di build senza una ragione tecnica e senza evidenziare l'impatto.
- Non compilare automaticamente il progetto: la prima compilazione la esegue l'utente. Compilare, o eseguire test che richiedono la compilazione, solo quando l'utente lo chiede esplicitamente. Questa regola vale anche per la verifica con FLTK della sezione 5.
- Dopo le modifiche, indicare chiaramente cosa non è stato compilato o provato e cosa resta da verificare.
