/*@create-file:build.opt@
// Opções de compilação para o sketch E para as bibliotecas (recurso do core ESP8266 3.x:
// https://arduino-esp8266.readthedocs.io/en/latest/faq/a06-global-build-options.html).
// Cada linha abaixo vira um -D na compilação de tudo. Linhas com // são comentários.
//
// WM_NODEBUG: tira as mensagens de depuração do WiFiManager (textos no Serial), para o
// programa ficar menor e a atualização pela rede caber num ESP-01S de 1 MB.
-DWM_NODEBUG
*/
