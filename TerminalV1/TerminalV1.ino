////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ТЕРМИНАЛ ПЛАТЕЖНОЙ СИСТЕМЫ CYBERPUNK //
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Библиотеки ------------------------------------------------------------------------------------------------------------------------------------------------------
#include "TerminalSettings.h"							// Конфигурируемые настройки терминала
#include "SimpleSerialPrint.h"							// Вывод в serial от Ереси
#include "CyberpunkMySQL.h"								// Методы для работы со стражной MySQL базой от Ереси
#include "CyberpunkRFID.h"								// Методы для работы с RFID от Ереси
#include "Keypad.h"										// Матричный дисплей
#include "TonTimer.h"									// TON timer
#include <buildTime.h>									// Дата время компиляции
#include <Preferences.h>								// Энергонезависимая память EEPROM Preferences (NVS)
#include "CyberpunkTFT.h"								// Методы для работы с дисплеем от Ереси
#include "CyberpunkTime.h"								// Время и часы от Ереси

// Глобальные переменные -------------------------------------------------------------------------------------------------------------------------------------------

Keypad keyboard = Keypad(								// Клавиатура
    makeKeymap(keyboardMap),
    KEY_ROW_PINS,
    KEY_COL_PINS,
    KEY_ROWS_COUNT,
    KEY_COLS_COUNT);
Preferences preferences;								// Объект для работы с энергонезависимой памятью
bool vostokMode = false;								// Если TRUE - оформление востока, переводит losa, нет ограничение кратности перевода 100
uint64_t senderCardId = 0;								// card id отправителя перевода
uint64_t receiverCardId = 0;							// card id получателя перевода
uint32_t amount = 0;									// Сумма перевода
bool resetInactiveTimer = false;						// Флаг обнуления таймер сброса состояния терминала в исходное

enum class State {										// Состояния алгоритма терминала
	WAIT_FOR_SENDER_CARD,								// Ожидание первой карты - отправителя
	WAIT_FOR_RECEIVER_CARD,								// Ожидание второй карты - получателя
	WAIT_FOR_AMOUNT,									// Ожидание ввода суммы перевода
	PERFORM_TRANSFER,									// Выполнение перевода
	SHOW_ERROR											// Показывание экрана ошибки до тех пор таймаут не переведет на начальную стадию
};
State state = State::WAIT_FOR_SENDER_CARD;				// Текущее состояние

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ФУНКЦИИ //
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Функция сброса состояния терминала на исходное
void stateReset() {
	state = State::WAIT_FOR_SENDER_CARD;
	senderCardId = 0;
	receiverCardId = 0;
	amount = 0;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
void setup() {
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

	// Serial -------------------------------------------------------------------------------------------------------------------------------------------------------

	Serial.begin(115200);
	//delay(2000);
	//while (!Serial && millis() < 5000); // wait for serial port to connect

	// Приветствие пользователю в Serial
	#pragma region Hellow
	ENTER;
	PRINTL("//////////////////////////////////////////////////////////////////////////////");
	PRINTL("Терминал оплаты на ПРИ Cyberpunk.");
	PRINTL("(с) МГ НОЧНАЯ СТРАЖА и ДМИТРИЙ *ЕРЕСЬ* ЕРИСОВ, 2026-2027гг.");
	ESP32_MYSQL_DISPLAY1("\nЗапуск устройства на плате:", ARDUINO_BOARD);
	PRINT("Дата компиляции: ");
	PRINT(BUILD_YEAR);
	PRINT(".");
	PRINT(BUILD_MONTH);
	PRINT(".");
	PRINT(BUILD_DAY);
	PRINT(" ");
	PRINT(BUILD_HOUR);
	PRINT(":");
	PRINT(BUILD_MIN);
	PRINT(":");
	PRINTL(BUILD_SEC);
	ENTER;
	#pragma endregion

	// Клавиатура ---------------------------------------------------------------------------------------------------------------------------------------------------
	// keyboard.setDebounceTime(10);

	// Определение стороны восток/запад -----------------------------------------------------------------------------------------------------------------------------

	// Чтение из EEPROM стороны
	preferences.begin("terminalPref", false);					// Открыть область памяти terminalPref на чтение и запись
	vostokMode = preferences.getBool("vostokMode");				// Прочитать значение стороны, если его там нет вернет false
	PRINTL2("vostokMode = ", vostokMode);

	// Проверка не нужно ли переключить сторону
	char _keyPressed = keyboard.getKey();
	if (_keyPressed == KEY_SWITCH_VOSTOK_ZAPAD) {
		// Во время запуска нажата клавиша смены стороны восток/запад
		vostokMode = !vostokMode;								// Сменить сторону
		PRINTL2("Смена стороны, теперь vostokMode = ", vostokMode);
		preferences.putBool("vostokMode",vostokMode);			// Запись в энергонезависимую память новое значение
	}

	// Энергонезависимая память - завершение работы
	preferences.end();

	// SPI для RFID и TFT -------------------------------------------------------------------------------------------------------------------------------------------
	SPI.begin();

	// RFID ---------------------------------------------------------------------------------------------------------------------------------------------------------
	rfidInit();

	// Дисплей ------------------------------------------------------------------------------------------------------------------------------------------------------
	tftInit(vostokMode);

	// WiFi ---------------------------------------------------------------------------------------------------------------------------------------------------------
	WiFi.onEvent(wifiEvent);							// Назначение обработчика для событий WiFi

	// Диагностические сообщения
	ESP32_MYSQL_DISPLAY1("Подключение WiFi к", WIFI_SSID);
	tftSetScreen(TftScreen::Connecting{});
	WiFi.begin(WIFI_SSID, WIFI_PASSW);
	while (WiFi.status() != WL_CONNECTED) {
		delay(500);
		ESP32_MYSQL_DISPLAY0(".");
	}
	ESP32_MYSQL_DISPLAY1(" Подключено к WiFi. IP:", WiFi.localIP());
	tftSetScreen(TftScreen::StartupOk{});
	PRINTL("======= Запуск завершен ======= ");
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
void loop() {
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

	mysqlProcessing(WiFi.status() == WL_CONNECTED);		// Открыть и поддерживать соединение с БД
	timeProcessing();									// Вычисление и синхронизация с БД времени
	tftProcessing(timeGetUnixTime());					// TFT дисплей
	rfidProcessing();									// RFID считыватель

	// Обработка пропажи и появления связи (переход на главный экран после запуска осуществляется здесь)
	static bool prevLinkOk = false;
	bool _linkOk = (WiFi.status() == WL_CONNECTED) && mysqlIsConnected();
	if (!_linkOk && prevLinkOk) {
		// Исчезновение связи
		tftSetScreen(TftScreen::ErrLink{});
		stateReset();
	}
	if (_linkOk && !prevLinkOk) {
		// Появление связи
		tftSetScreen(TftScreen::Main{});
	}
	prevLinkOk = _linkOk;

	// Конечный автомат состояний терминала
	if (_linkOk) {
		// Есть связь
		switch (state) {

		case State::WAIT_FOR_SENDER_CARD:
			bool _readError = false;
			uint64_t _cardId = 0;
			if (rfidIsNewAvailable(_readError, _cardId)) {
				// Считала новая метка
				if (_readError) {
					// Ошибка при чтении
					tftSetScreen(TftScreen::ErrReadCard{});
					state = State::SHOW_ERROR;
				}
				else {
					// Успешное чтение
					
				}
			}
			break;
		
		default:
			break;
		}
	}

	// Сброс состояния в исходное по таймауту неактивности
	static TonTimer inactiveTimer;
	bool _inactiveTimerOn = true;						// Таймер считает
	if (!resetInactiveTimer || state == State::WAIT_FOR_SENDER_CARD || !_linkOk) {
		// Не надо считать когда фронт обнуления таймера, итак исходное состояние, когда нет связи (постоянно вкл экран ошибки связи, конечный автомат не работает)
		_inactiveTimerOn = false;
	}
	inactiveTimer.Parameters(_inactiveTimerOn, INACTIVE_TIMEOUT, TimeFormat::Seconds);
	resetInactiveTimer = false;
	if (inactiveTimer.Q()) {
		tftSetScreen(TftScreen::Main{});
		stateReset();
	}

	// СТАРЫЙ КОД----------------------------------------------------------------------------------------------------------------------------------------------------
	/*
	// Опрос клавиатуры, ввод суммы перевода ------------------------------------------------------------------------------------------------------------------------
	char _keyPressed = keyboard.getKey();
	if (_keyPressed != NO_KEY) {
		// Только что нажата одна из кнопок
		static uint64_t number = 0;							// Вводимое с клавиатуры число
		resetWaitForAmountTimer = true;						// Сбросить таймаут на ввод суммы перевода при нажатии на любую клавишу
		if (state == State::WAIT_FOR_AMOUNT) {
			// Стадия перевода - ввод суммы
			if (_keyPressed >= '0' && _keyPressed <= '9') {
				// Нажата кнопка от 0 до 9
				number = number * 10 + (_keyPressed - '0');	// Собрать вводимое в числовом представлении
				PRINT(_keyPressed);
				tftSetScreen(TftScreen::TransAmount{number});
			}
			else if (_keyPressed == '#') {
				// Нажато подтверждение ввода
				ENTER;
				if (number <= UINT32_MAX) {
					// Введенное число корректно (влезает в uint32)
					amount = number;
					state = State::PERFORM_TRANSFER;		// Начать перевод
				}
				else {
					// Введенное число некорректно
					PRINTL("Некорректное число.");
				}
				PRINTL2("Сумма для перевода: ", amount);
				number = 0;
			}
			else if (_keyPressed == '*') {
				// Нажата отмена ввода
				ENTER;
				PRINTL("Отмена ввода, ввод начинается заново.");
				number = 0;
			}
		}
		else {
			// Стадия перевода - другая, не ввод суммы
			number = 0;
		}
	}

	// Опрос RFID меток, вывод баланса, запись id отправителя и получателя ------------------------------------------------------------------------------------------
	uint64_t _rfidCardId = 0;
	checkAndReadRfid(_rfidCardId);
	// Проверка была ли считана метка
	if (_rfidCardId != 0) {
		// Метка считана
		// PRINTL2("Считана метка cardId = ",_rfidCardId);
		if (_rfidCardId != rfidPrevCardId) {
			// Это считывание новой метки
			rfidPrevCardId = _rfidCardId;
			PRINTL2("Считана новая метка, cardId = ",_rfidCardId);
			// PRINTL("Запрос баланса в БД...");
			// Запросить баланс в БД
			if (mysqlIsConnected()) {
				// Соединение с БД есть
				int32_t _balance = 0;
				String _name = "";
				MySQLMethodsError _errCode = mysqlReadBalanceAndName(_rfidCardId,false,_balance,_name);
				mysqlPrintErrCode(_errCode);
				PRINTL2("Имя: ",_name);
				PRINTL2("Баланс: ",_balance);
				tftSetScreen(TftScreen::Balance{_name,_balance});
				// Стадия перевода
				switch (state) {
					case State::WAIT_FOR_SENDER_CARD:
						// Это первое прикладывание карты - карта отправителя
						senderCardId = _rfidCardId;
						state = State::WAIT_FOR_RECEIVER_CARD;	// Перейти к ожиданию карты получателя
						PRINTL2("Отправитель: ",_name);
						break;
					case State::WAIT_FOR_RECEIVER_CARD:
						// Это второе прикладывание карты - карта получатея
						receiverCardId = _rfidCardId;
						state = State::WAIT_FOR_AMOUNT;			// Перейти к вводу суммы перевода
						PRINTL2("Получатель: ",_name);
						tftSetScreen(TftScreen::TransAmount{0});
						break;
				}
			}
			else {
				// Нет соединения с БД
				ESP32_MYSQL_DISPLAY("Нет соединения c БД.");
			}
		}
	}

	// Кулдаун считывания метки
	static TonTimer newCardTimer;
	newCardTimer.Parameters(rfidPrevCardId != 0, 2.0, TimeFormat::Seconds);
	if (newCardTimer.Q()) {
		// Кулдаун завершен
		rfidPrevCardId = 0;
	}

	// Перевод ------------------------------------------------------------------------------------------------------------------------------------------------------

	// Таймаут на прикладывание карты получателя при переводе
	static TonTimer waitForReceiverCardTimer;
	waitForReceiverCardTimer.Parameters(state == State::WAIT_FOR_RECEIVER_CARD, 10.0, TimeFormat::Seconds);
	if (waitForReceiverCardTimer.Q()) {
		// Вышло время на прикладывание карты получателя
		PRINTL("Таймаут считывания карты получателя, сброс перевода, снова ожидаю карту отправителя.");
		state = State::WAIT_FOR_SENDER_CARD;	// Вернуться в исходное состояние, снова ждать карту отправителя
		amount = 0;
		senderCardId = 0;
		receiverCardId = 0;
	}

	// Таймаут на ввод суммы при переводе
	static TonTimer waitForAmountTimer;
	waitForAmountTimer.Parameters(state == State::WAIT_FOR_AMOUNT && !resetWaitForAmountTimer, 15.0, TimeFormat::Seconds);
	resetWaitForAmountTimer = false;
	if (waitForAmountTimer.Q()) {
		// Вышло время на ввод суммы (время с момента нажатия на последнюю кнопку)
		PRINTL("Таймаут ввода суммы, сброс перевода, снова ожидаю карту отправителя.");
		state = State::WAIT_FOR_SENDER_CARD;	// Вернуться в исходное состояние, снова ждать карту отправителя
		amount = 0;
		senderCardId = 0;
		receiverCardId = 0;
	}

	// Выполнение перевода
	if (state == State::PERFORM_TRANSFER) {
		// Стадия перевода - выполнить перевод
		MySQLMethodsError _errCode = mysqlTransferBalance(senderCardId,receiverCardId,amount,false);
		mysqlPrintErrCode(_errCode);
		state = State::WAIT_FOR_SENDER_CARD;	// Вернуться на исходную в ожидании нового перевода
	}
		*/

	// WiFi ---------------------------------------------------------------------------------------------------------------------------------------------------------

	// Переподключение WiFi при проблемах связи
	static bool wifiReconnecting = false;
	static TonTimer wifiReconnectTimer;
	if (WiFi.status() == WL_CONNECTED && wifiReconnecting) {
		// Успешно переподключился
		wifiReconnecting = false;
		PRINTL("Успешное подключение к WiFi.");
	}
	if (wifiReconnectTimer.Q() && wifiReconnecting) {
		// Таймаут попытки соединения
		wifiReconnecting = false;
		PRINTL("Не удалось подключится к WiFi.");
	}
	wifiReconnectTimer.Parameters(wifiReconnecting,5.0,TimeFormat::Seconds);
	
	// Проверка WiFi
	if (WiFi.status() != WL_CONNECTED) {
		// WiFi не подключен
		if (!wifiReconnecting) {
			// Отсутствие подключения только что обнаружено - начать переподключение
			PRINTL3("WiFi не подключен. WiFi status = ",WiFi.status(),". Переподключение...");
			WiFi.reconnect();
			wifiReconnecting = true;
		}
	}

}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ОБРАБОТЧИК СОБЫТИЙ WIFI //
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

void wifiEvent(WiFiEvent_t event)
{
    switch (event)
    {
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            PRINTL("Отключен от WiFi.");
            //WiFi.reconnect();
            break;
    }
}