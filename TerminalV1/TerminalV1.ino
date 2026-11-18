////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ТЕРМИНАЛ ПЛАТЕЖНОЙ СИСТЕМЫ CYBERPUNK //
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Библиотеки ------------------------------------------------------------------------------------------------------------------------------------------------------
#include "TerminalSettings.h"							// Конфигурируемые настройки терминала
#include "SimpleSerialPrint.h"							// Вывод в serial от Ереси
#include "CyberwallMySQL.h"								// Методы для работы со стражной MySQL базой от Ереси
#include "CyberwallRFID.h"								// Методы для работы с RFID от Ереси
#include "Keypad.h"										// Матричная клавиатура
#include "TonTimer.h"									// TON timer
#include <buildTime.h>									// Дата время компиляции
#include <Preferences.h>								// Энергонезависимая память EEPROM Preferences (NVS)
#include "TerminalTFT.h"								// Методы для работы с дисплеем от Ереси
#include "CyberwallTime.h"								// Время и часы от Ереси
#include <esp_task_wdt.h>								// Вотчдог
#include <WiFi.h>										// WiFi
#include "CyberwallBuzzer.h"							// Последовательности звуковых сигналов зуммера от Ереси

// Глобальные переменные -------------------------------------------------------------------------------------------------------------------------------------------

Keypad keyboard = Keypad(								// Клавиатура
    makeKeymap(keyboardMap),
    KEY_ROW_PINS,
    KEY_COL_PINS,
    KEY_ROWS_COUNT,
    KEY_COLS_COUNT);
WiFiClient wifiClient;									// Встроенный WiFi
CyberwallMySQL mysql(									// Cyberwall БД
	wifiClient,
	MYSQL_SERVER_IP,
	MYSQL_SERVER_PORT,
	MYSQL_USER,
	MYSQL_PASSW,
	MYSQL_DB_CONFIG,
	MYSQL_RECONNECT_INTERVAL
);
CyberwallClock deviceClock(								// Часы
    TIME_SYNC_INTERVAL,
    TIME_SYNC_RANDOM,
    TIME_ZONE,
    TIME_RETRY_AFTER_ERR
);
CyberwallRFID rfid(										// RFID
	RFID_PIN_SS,
	RFID_PIN_RST,
	RFID_CARD_ID_BLOCK_NO,
	RFID_SECUR_BLOCK_NO,
	RFID_KEY_A,
	RFID_REREADING_TIMEOUT,
	RFID_READ_RETRY_TIMEOUT,
	RFID_MAX_READ_RETRIES
);
Preferences 	preferences;							// Объект для работы с энергонезависимой памятью
CyberwallBuzzer buzzer(BUZZER_PIN);						// Зуммер

bool 			vostokMode 			= false;			// Если TRUE - оформление востока, переводит losa, нет ограничение кратности перевода 100
uint64_t 		senderCardId 		= 0;				// card id отправителя перевода
uint64_t 		receiverCardId 		= 0;				// card id получателя перевода
uint32_t 		amount 				= 0;				// Сумма перевода
int32_t 		balance 			= 0;				// Баланс на счету
String 			name 				= "";				// Имя пользователя
bool 			resetInactiveTimer 	= false;			// Флаг обнуления таймера сброса состояния терминала в исходное

enum class State {										// Состояния алгоритма терминала
	WAIT_SENDER_CARD,									// Ожидание первой карты - отправителя
	GET_SENDER_DATA,									// Получение данных отправителя из БД
	WAIT_SELECT_ACTION,									// Ожидание выбора пользователя - показать баланс или совершать перевод
	WAIT_INPUT_AMOUNT,									// Ожидание ввода суммы перевода
	WAIT_RECEIVER_CARD,									// Ожидание второй карты - получателя
	TRANSFER_BALANCE,									// Выполнение перевода
	SHOW_RESULT											// Показывание экрана результата/ошибки при готовности принять новую карту, ожидание возврата на исходное состояние, последнее состояние в алгоритме
};
State state = State::WAIT_SENDER_CARD;					// Текущее состояние

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ФУНКЦИИ //
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Функция сброса состояния терминала на исходное
void stateReset() {
	state = State::WAIT_SENDER_CARD;
	senderCardId = 0;
	receiverCardId = 0;
	amount = 0;
	balance = 0;
	name = "";
	PRINTL("state: stateReset");
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
void setup() {
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

	// Serial -------------------------------------------------------------------------------------------------------------------------------------------------------

	Serial.begin(115200);
	//delay(2000);
	//while (!Serial && millis() < 5000); // wait for serial port to connect

	// Приветствие пользователю в Serial
	#pragma region Hello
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

	// Вотчдог -----------------------------------------------------------------------------------------------------------------------------------------------------
	// Инициализация по умолчанию выполняется автоматически ESP-IDF, время по умолчанию CONFIG_ESP_TASK_WDT_TIMEOUT_S = 5 секунд
	// Также контроллируется IDLE0, IDLE1 нет
	esp_task_wdt_config_t wdtConfig = {
		.timeout_ms = 10000,				// Время в мс (по умолчанию 5 сек)
		.idle_core_mask = 1 << 0,			// Перезагрузка если ядро 0 долго не было в IDLE (так сделано по умолчанию)
		.trigger_panic = true				// При срабатывании выполнить panic handle
	};
	esp_task_wdt_reconfigure(&wdtConfig);	// Переконфигурировать wdt
	enableLoopWDT();	// Добавить к контролю setup и loop (в задаче taskLoop), также включает автоматический сброс вотчдог каждый цикл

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
	rfid.init();

	// Дисплей ------------------------------------------------------------------------------------------------------------------------------------------------------
	tftInit(vostokMode);

	// Зуммер -------------------------------------------------------------------------------------------------------------------------------------------------------
	buzzer.init();

	// WiFi ---------------------------------------------------------------------------------------------------------------------------------------------------------
	WiFi.setHostname(WIFI_HOSTNAME);							// Задать имя устройства в сети
	WiFi.onEvent(wifiEvent);									// Назначение обработчика для событий WiFi
	ESP32_MYSQL_DISPLAY1("Подключение WiFi к", WIFI_SSID);
	tftSetScreen(TftScreen::Connecting{});
	WiFi.begin(WIFI_SSID, WIFI_PASSW);
	while (WiFi.status() != WL_CONNECTED) {
		delay(500);
		ESP32_MYSQL_DISPLAY0(".");
	}
	ESP32_MYSQL_DISPLAY1(" Подключено к WiFi. IP:", WiFi.localIP());
	tftSetScreen(TftScreen::ErrLink{});	// Экран ошибки связи с БД чтобы при отсутствии связи после запуска отображалась она
	buzzer.play(BUZZER_SUCCESS_MAJOR);
	PRINTL("======= Запуск завершен ======= ");
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
void loop() {
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

	// Обработка переферии =========================================================================================================================================

	mysql.processing(WiFi.status() == WL_CONNECTED);		// Открыть и поддерживать соединение с БД
	bool _linkOk = (WiFi.status() == WL_CONNECTED) && mysql.isConnected();

	// Синхронизация времени с MySQL
	if (_linkOk && deviceClock.needsSync()) {
		// Есть связь и требуется синхронизация
		uint32_t _newTimeUtc = 0;
		CyberwallMySQL::Error _errCode = mysql.getTime(_newTimeUtc);
		if (_errCode == CyberwallMySQL::Error::NO_ERROR
			&& deviceClock.sync(_newTimeUtc)) {
			// Успешная синхронизация
			PRINTL2("Успешная синхронизация времени: ", _newTimeUtc);
		}
		else {
			// Ошибка синхронизации
			deviceClock.syncFailed();
			PRINT("Ошибка синхронизации времени: ");
			if (_errCode != CyberwallMySQL::Error::NO_ERROR) {
				CyberwallMySQL::printErrCode(_errCode);
			}
			else {
				PRINTL("Полученное время равно нулю или другая ошибка.");
			}
		}
	}
	
	tftProcessing(deviceClock.getLocalTime(), amount);		// TFT дисплей
	rfid.processing();										// RFID считыватель
	buzzer.processing();									// Зуммер

	// Обработка пропажи и появления связи (переход на главный экран после запуска осуществляется здесь) ===========================================================

	static bool prevLinkOk = false;
	if (!_linkOk && prevLinkOk) {
		// Исчезновение связи
		PRINTL4("Нет связи. WiFi.status = ", WiFi.status(), ", mysqlIsConnected = ", mysql.isConnected());
		tftSetScreen(TftScreen::ErrLink{});
		buzzer.play(BUZZER_ERROR_MAJOR);
		stateReset();
	}
	if (_linkOk && !prevLinkOk) {
		// Появление связи
		PRINTL4("Восстановление связи. WiFi.status = ", WiFi.status(), ", mysqlIsConnected = ", mysql.isConnected());
		tftSetScreen(TftScreen::Main{});
		buzzer.play(BUZZER_SUCCESS_MAJOR);
	}
	prevLinkOk = _linkOk;

	// Конечный автомат состояний терминала ========================================================================================================================

	if (_linkOk) {
		// Есть связь
		CyberwallRFID::Error _rfidError = CyberwallRFID::Error::NO_ERROR;
		CyberwallMySQL::Error _mysqlError = CyberwallMySQL::Error::NO_ERROR;
		char _keyPressed = NO_KEY;

		switch (state) {

		// Ожидание карты ------------------------------------------------------------------------------------------------------------------------------------------
		case State::SHOW_RESULT:											// При SHOW_RESULT когда показывается другой экран также уже можно прикладывать новые карты
			senderCardId = 0;
			receiverCardId = 0;
			amount = 0;
			balance = 0;
			name = "";
		case State::WAIT_SENDER_CARD:
			_rfidError = CyberwallRFID::Error::NO_ERROR;
			if (rfid.isNewAvailable(_rfidError, senderCardId)) {
				// Считана новая метка
				resetInactiveTimer = true;
				if (_rfidError == CyberwallRFID::Error::OTHER) {
					// Не специфическая ошибка при чтении
					tftSetScreen(TftScreen::ErrReadCard{});
					state = State::SHOW_RESULT;
					buzzer.play(BUZZER_ERROR_MAJOR);
					PRINTL("state: WAIT_SENDER_CARD -> SHOW_RESULT");
				}
				else if (_rfidError == CyberwallRFID::Error::CARD_ID_EMPTY) {
					// Считана карта с cardId = 0
					tftSetScreen(TftScreen::ErrReadCardIdEmpty{});
					state = State::SHOW_RESULT;
					buzzer.play(BUZZER_ERROR_MAJOR);
					PRINTL("state: WAIT_SENDER_CARD -> SHOW_RESULT");
				}
				else {
					// Успешное чтение
					state = State::GET_SENDER_DATA;
					PRINTL("state: WAIT_SENDER_CARD -> GET_SENDER_DATA");
				}
			}
			break;

		// Получение данных по карте из БД -------------------------------------------------------------------------------------------------------------------------
		case State::GET_SENDER_DATA:
			_mysqlError = mysql.readBalanceAndName(senderCardId, vostokMode, balance, name);
			CyberwallMySQL::printErrCode(_mysqlError);
			resetInactiveTimer = true;
			switch (_mysqlError) {
			case CyberwallMySQL::Error::NO_ERROR:
				// Успешное чтение
				tftSetScreen(TftScreen::ReadOk{});
				state = State::WAIT_SELECT_ACTION;
				buzzer.play(BUZZER_SUCCESS_MINOR);
				PRINTL("state: GET_SENDER_DATA -> WAIT_SELECT_ACTION");
				break;
			case CyberwallMySQL::Error::USER_NOT_FOUND:
				// Пользователь не найден в БД
				tftSetScreen(TftScreen::ErrUserNotFound{});
				state = State::SHOW_RESULT;
				buzzer.play(BUZZER_ERROR_MAJOR);
				PRINTL("state: GET_SENDER_DATA -> SHOW_RESULT");
				break;
			default:
				// Любая другая ошибка
				tftSetScreen(TftScreen::ErrOperation{String((uint8_t)(_mysqlError))});
				state = State::SHOW_RESULT;
				buzzer.play(BUZZER_ERROR_MAJOR);
				PRINTL("state: GET_SENDER_DATA -> SHOW_RESULT");
				break;
			}
			break;

		// Выбор пользователя - показать баланс или переводить -----------------------------------------------------------------------------------------------------
		case State::WAIT_SELECT_ACTION:
			_keyPressed = keyboard.getKey();
			if (_keyPressed == '*') {
				// Нажата звездочка - отображение баланса
				resetInactiveTimer = true;
				tftSetScreen(TftScreen::Balance{name, balance});
				state = State::SHOW_RESULT;
				buzzer.play(BUZZER_ACTION_OK);
				PRINTL("state: WAIT_SELECT_ACTION -> SHOW_RESULT");
			}
			if (_keyPressed == '#') {
				// Нажата решетка - перевод
				resetInactiveTimer = true;
				tftSetScreen(TftScreen::TransAmount{});
				state = State::WAIT_INPUT_AMOUNT;
				buzzer.play(BUZZER_ACTION_OK);
				PRINTL("state: WAIT_SELECT_ACTION -> WAIT_INPUT_AMOUNT");
			}
			break;

		// Ввод суммы перевода -------------------------------------------------------------------------------------------------------------------------------------
		case State::WAIT_INPUT_AMOUNT:
			_keyPressed = keyboard.getKey();
			if (_keyPressed != NO_KEY) {
				// Нажата клавиша
				resetInactiveTimer = true;
				if (_keyPressed >= '0' && _keyPressed <= '9') {
					// Нажата цифра от 0 до 9
					uint8_t _digit = _keyPressed - '0';			// Перевод char в uint8_t
					if (amount <= (INT32_MAX - _digit) / 10) {
						// Число поместится на экран и не приведет к переполнению поля в БД которое INT32 - ввод такой суммы разрешен
						amount = amount * 10 + _digit;			// Собрать вводимое в числовом представлении
						PRINT(_keyPressed);
						buzzer.play(BUZZER_ACTION_OK);
					}
					else {
						// Число не поместится на экран или приведет к переполнению - ввод такой суммы не разрешен
						buzzer.play(BUZZER_ACTION_DENIED);
					}
				}
				else if (_keyPressed == '#') {
					// Нажата решетка - подтверждение ввода
					ENTER;
					if (!vostokMode) {
						// На западе введенную сумму автоматически округлить до ближайших сотен
						// Даже если после округления в большую сторону amount превысит INT32_MAX, то он uint32 и это будет обработано ошибкой процедуры БД
						amount = ((amount + 50) / 100) * 100;
					}
					tftSetScreen(TftScreen::TransReceiverCard{});
					state = State::WAIT_RECEIVER_CARD;
					buzzer.play(BUZZER_ACTION_OK);
					PRINTL("state: WAIT_INPUT_AMOUNT -> WAIT_RECEIVER_CARD");
				}
				else if (_keyPressed == '*') {
					// Нажата звездочка - очистка ввода
					buzzer.play(BUZZER_ACTION_OK);
					ENTER;
					PRINTL("Отмена ввода, ввод начинается заново.");
					amount = 0;
				}
			}
			break;

		// Ожидание карты получателя -------------------------------------------------------------------------------------------------------------------------------
		case State::WAIT_RECEIVER_CARD:
			_rfidError = CyberwallRFID::Error::NO_ERROR;
			if (rfid.isNewAvailable(_rfidError, receiverCardId)) {
				// Считана новая метка
				resetInactiveTimer = true;
				if (_rfidError == CyberwallRFID::Error::OTHER) {
					// Не специфическая ошибка при чтении
					tftSetScreen(TftScreen::ErrReadCard{});
					state = State::SHOW_RESULT;
					buzzer.play(BUZZER_ERROR_MAJOR);
					PRINTL("state: WAIT_RECEIVER_CARD -> SHOW_RESULT");
				}
				else if (_rfidError == CyberwallRFID::Error::CARD_ID_EMPTY) {
					// Считана карта с cardId = 0
					tftSetScreen(TftScreen::ErrReadCardIdEmpty{});
					state = State::SHOW_RESULT;
					buzzer.play(BUZZER_ERROR_MAJOR);
					PRINTL("state: WAIT_RECEIVER_CARD -> SHOW_RESULT");
				}
				else {
					// Успешное чтение
					state = State::TRANSFER_BALANCE;
					PRINTL("state: WAIT_RECEIVER_CARD -> TRANSFER_BALANCE");
				}
			}
			break;

		// Выполнение перевода -------------------------------------------------------------------------------------------------------------------------------------
		case State::TRANSFER_BALANCE:
			_mysqlError = mysql.transferBalance(senderCardId, receiverCardId, amount, vostokMode);
			CyberwallMySQL::printErrCode(_mysqlError);
			resetInactiveTimer = true;
			switch (_mysqlError) {
			case CyberwallMySQL::Error::NO_ERROR:
				// Успешный перевод
				tftSetScreen(TftScreen::TransSuccess{});
				state = State::SHOW_RESULT;
				buzzer.play(BUZZER_SUCCESS_MAJOR);
				PRINTL("state: TRANSFER_BALANCE -> SHOW_RESULT");
				break;
			case CyberwallMySQL::Error::USER_NOT_FOUND:
			case CyberwallMySQL::Error::RECEIVER_NOT_FOUND:
				// Отправитель или получатель не найден в БД
				tftSetScreen(TftScreen::ErrUserNotFound{});
				state = State::SHOW_RESULT;
				buzzer.play(BUZZER_ERROR_MAJOR);
				PRINTL("state: TRANSFER_BALANCE -> SHOW_RESULT");
				break;
			case CyberwallMySQL::Error::ZERO_DENY:
				// Недостаточно средств
				amount = 0;		// Подготовка к переходу к прошлому экрану - на нем не должна отобразится прошлая сумма
				tftSetScreen(TftScreen::ErrTransZero{});
				state = State::SHOW_RESULT;
				buzzer.play(BUZZER_ERROR_MINOR);
				PRINTL("state: TRANSFER_BALANCE -> SHOW_RESULT");
				break;
			case CyberwallMySQL::Error::RECEIVER_OVERFLOW:
				// В получателя столько не влезет (INT32 переполнится)
				amount = 0;		// Подготовка к переходу к прошлому экрану - на нем не должна отобразится прошлая сумма
				tftSetScreen(TftScreen::ErrTransOverflow{});
				state = State::SHOW_RESULT;
				buzzer.play(BUZZER_ERROR_MAJOR);
				PRINTL("state: TRANSFER_BALANCE -> SHOW_RESULT");
				break;
			case CyberwallMySQL::Error::INCORRECT_DATA:
			case CyberwallMySQL::Error::QUERY_ERROR:
				// Ошибка при выполнении запроса - неизвестно был ли выполнен перевод и какой его результат
				tftSetScreen(TftScreen::ErrTransResultUnknown{});
				state = State::SHOW_RESULT;
				buzzer.play(BUZZER_ERROR_MAJOR);
				PRINTL("state: TRANSFER_BALANCE -> SHOW_RESULT");
				break;
			default:
				// Любая другая ошибка
				tftSetScreen(TftScreen::ErrOperation{String((uint8_t)(_mysqlError))});
				state = State::SHOW_RESULT;
				buzzer.play(BUZZER_ERROR_MAJOR);
				PRINTL("state: TRANSFER_BALANCE -> SHOW_RESULT");
				break;
			}
			break;

		// Неизвестное состояние -----------------------------------------------------------------------------------------------------------------------------------
		default:
			stateReset();
			PRINTL("state: НЕИЗВЕСТНОЕ СОСТОЯНИЕ!");
			break;

		} // switch конечного автомата
	} // linkOk

	// Сброс состояния в исходное по таймауту неактивности =========================================================================================================

	static TonTimer inactiveTimer;
	bool _inactiveTimerOn = true;						// Таймер считает
	if (resetInactiveTimer || state == State::WAIT_SENDER_CARD || !_linkOk) {
		// Не надо считать когда фронт обнуления таймера, итак исходное состояние, когда нет связи (постоянно вкл экран ошибки связи, конечный автомат не работает)
		_inactiveTimerOn = false;
	}
	inactiveTimer.Parameters(_inactiveTimerOn, INACTIVE_TIMEOUT, TimeFormat::Seconds);
	resetInactiveTimer = false;
	if (inactiveTimer.Q()) {
		tftSetScreen(TftScreen::Main{});
		PRINTL("state: INACTIVE TIMEOUT");
		stateReset();
		buzzer.play(BUZZER_ACTION_OK);
	}

	// Диагностика в Serial ========================================================================================================================================

	// Просто печатает обратно строку, которкую получает - для разделителей чтобы в логах лучше понимать
	if (Serial.available()) {
		Serial.println(Serial.readStringUntil('\n'));
	}

	// WiFi ========================================================================================================================================================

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

void wifiEvent(WiFiEvent_t event, WiFiEventInfo_t info)
{
    switch (event)
    {
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
           	PRINTL2("WiFi Event: отключен. reason = ", info.wifi_sta_disconnected.reason);
            //WiFi.reconnect();
            break;
		case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            PRINTL2("WiFi Event: подключен. IP: ", WiFi.localIP());
            break;
		default:
			PRINTL2("WiFi Event: ",event);
			break;
    }
}