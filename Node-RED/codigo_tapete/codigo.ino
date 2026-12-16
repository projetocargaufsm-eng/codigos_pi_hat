const int pinoTapete = 8;

// Configuração lógica do tapete (ajuste conforme o seu hardware):
// Se o tapete fecha curto (liga) ao ser pressionado e abre (desliga) no ar, use HIGH_STATE_PRESSED = HIGH.
// Se o tapete funcionar como um botão pull-up invertido, altere para LOW.
const int PRESENSIONADO = HIGH; 

unsigned long tempoInicioVoo = 0;
unsigned long tempoFimVoo = 0;
unsigned long tempoVooMs = 0;
bool noAr = false;
bool estadoAnterior = PRESENSIONADO;

void setup() {
  Serial.begin(115200);
  
  // Configura o pino 8 com resistor pull-up interno caso o circuito fique flutuando,
  // ou mude para INPUT simples se o seu hardware já possuir resistor externo.
  pinMode(pinoTapete, INPUT_PULLUP);
  
  Serial.println("Sistema de medicao de salto inicializado.");
}

void loop() {
  int estadoAtual = digitalRead(pinoTapete);

  // Detecta o momento exato em que os pés saem do tapete (transição de pressionado para solto)
  if (estadoAnterior == PRESENSIONADO && estadoAtual != PRESENSIONADO && !noAr) {
    tempoInicioVoo = micros(); // Usa micros() para máxima precisão na medição do tempo
    noAr = true;
  }

  // Detecta o momento em que o atleta aterrissa de volta no tapete
  if (estadoAnterior != PRESENSIONADO && estadoAtual == PRESENSIONADO && noAr) {
    tempoFimVoo = micros();
    noAr = false;
    
    // Calcula o tempo de voo em segundos
    tempoVooMs = tempoFimVoo - tempoInicioVoo;
    float t = (float)tempoVooMs / 1000000.0; // Converte microssegundos para segundos

    // Aplica a equação cinemática: h = (g * t^2) / 8
    // Onde g = 9.81 m/s^2
    float g = 9.81;
    float alturaMetros = (g * t * t) / 8.0;
    float alturaCm = alturaMetros * 100.0; // Converte para centímetros

    // Envia os dados pela porta serial
    Serial.println("Pulo detectado!");
    Serial.print("Tempo de voo: ");
    Serial.print(t, 4);
    Serial.println(" s");
    
    Serial.print("Altura do salto: ");
    Serial.print(alturaCm, 2);
    Serial.println(" cm");
    Serial.println("-----------------------------------");
  }

  estadoAnterior = estadoAtual;
}