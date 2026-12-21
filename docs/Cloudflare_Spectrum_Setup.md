# План подключения Cloudflare Spectrum

**Статус: проект конфигурации, не развёрнуто.** Тесты выполнены на localhost.
На 21.12.2026 пользовательский UDP с IP/DNS origin требует Spectrum
Enterprise (платное дополнение); бесплатный тариф недоступен.
Бета-вариант с Worker origin на Pro/Business не является прямым
проксированием существующего UDP-сервера по IP и также платный.
Источник: [Protocols per plan](https://developers.cloudflare.com/spectrum/protocols-per-plan/).

## Проектная схема

```
Client (X25519 / AES-256-GCM)
       | UDP/9000: game.example.com
       v
Cloudflare Spectrum edge (L3/L4 DDoS protection)
       | UDP/9000 (origin traffic)
       v
Firewall: allow Cloudflare IP ranges only
       |
       v
Origin: server.exe --secure --bind-any
```

1. При наличии соответствующего тарифа разместить сервер на VM с Windows,
   публичным origin IP и установленной сборкой OpenSSL 3. Запустить
   server.exe --secure --bind-any. Origin должен принимать UDP/9000.
2. Подключить принадлежащий владельцу домен к Cloudflare. Создать Spectrum
   application с протоколом UDP, именем game.example.com, edge port 9000
   и origin <IP VM>:9000. Это пример имени, не созданная запись.
   Оставить Proxy Protocol выключенным: текущий сервер не удаляет его
   дополнительный заголовок.
3. Проверить назначенную запись и адрес через DNS. Не публиковать
   реальный IP origin. Использовать штатную L3/L4 защиту Spectrum.
4. В облачном и локальном межсетевом экране разрешить входящий UDP/9000
   только для актуальных IPv4/IPv6 диапазонов Cloudflare, применимых
   к конфигурации, и запретить прямой доступ остальным источникам.
   Администрирование (например, RDP) ограничить доверенным адресом/частной сетью.
   Не открывать прежний экспериментальный порт UDP/54000 наружу.
5. С внешнего клиента выполнить
   `client.exe --secure --host game.example.com --shoot`. При успешной
   настройке ожидать KEY_EXCHANGE OK, получение ACK и AUTH_OK на сервере.
   Проверить источник пакетов на origin, доступность UDP/9000 через
   Spectrum и недоступность прямого обращения с внешнего адреса.
6. Зафиксировать фактические результаты: снимки Spectrum application,
   DNS, настроек защиты, firewall и открытых портов; вывод клиента/сервера.
   Эти проверки и скриншоты не выполнены и не подменяются макетами.

Spectrum защищает внешний сетевой периметр, а AES-GCM — конфиденциальность
и целостность прикладных пакетов. Для готового продукта требуется
аутентификация обмена ключами и дополнительная защита приложения от
истощения ресурсов.

Официальные материалы:
- [Get started](https://developers.cloudflare.com/spectrum/get-started/).
- [DDoS protection for Spectrum](https://developers.cloudflare.com/spectrum/about/ddos-for-spectrum/).
- [Cloudflare IP ranges](https://www.cloudflare.com/ips/).
