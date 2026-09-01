// Работа с часами и временем

#include "CyberpunkMySQL.h"									// Для вызова mysqlGetTime
#include "TerminalSettings.h"								// Для обращения к настройке частоты синхронизации
#include <SimpleSerialPrint.h>								// Для вывода диагностики

uint32_t 	timeServer 				= 0;					// Время полученное с сервера в момент последней синхронизации
uint32_t 	timeSyncMillis 			= 0;					// Локальное время с запуска (результат millis) в момент последней синхронизации
uint32_t 	timeSyncInterval 		= TIME_SYNC_INTERVAL;	// Интервал обновления в мс, после первой синхронизации увеличивается на случайную величину от 0 до TIME_SYNC_RANDOM во избежании множества одновременных запросов к БД
bool 		timeSyncFailReported 	= false;				// Сообщение о неудачной синхронизации уже было выведено в Serial
bool 		timeInitialized 		= false;				// После запуска устройства первоначальная синхронизация выполнена

// Работа часов, вызывать каждый цикл
// isMysqlConnected - наличие связи с БД для синхронизации
void timeProcessing(bool isMysqlConnected) {
    if ((millis()-timeSyncMillis >= timeSyncInterval) || !timeInitialized) {
		// С момента прошлой синхронизации прошло более TIME_SYNC_INTERVAL, либо это первоначальная синхронизация после запуска устройства
		if (isMysqlConnected) {
			uint32_t _newTimeFromServer;									// Время полученное от сервера
			MySQLError _errCode = mysqlGetTime(_newTimeFromServer);			// Получить время с сервера
			if (_errCode == MySQLError::NO_ERROR) {
				// Время успешно получено
				PRINTL2("timeProcessing: успешная синхронизация времени с БД: ", _newTimeFromServer);
				timeServer = _newTimeFromServer;
				timeSyncMillis = millis();
				timeSyncFailReported = false;
				if (!timeInitialized) {
					// Это первая синхронизация после запуска устройства
					timeInitialized = true;
					timeSyncInterval = timeSyncInterval + random(0,TIME_SYNC_RANDOM);
					PRINTL2("timeProcessing: установлен интервал синхронизации времени с БД (мс): ", timeSyncInterval);
				}
			}
			else {
				// Ошибка при получении времени - в следующий цикл попытаться снова
				if (!timeSyncFailReported) {
					// Сообщение об ошибке еще не выводилось
					PRINT("timeProcessing: ошибка синхронизации времени с БД, новая попытка каждый цикл. ");
					mysqlPrintErrCode(_errCode);
					timeSyncFailReported = true;
				}
			}
		}
		else {
			// Требуется синхронизация, но нет связи с БД
			if (!timeSyncFailReported) {
				// Сообщение об ошибке еще не выводилось
				PRINT("timeProcessing: требуется синхронизация времени, но нет связи с БД.");
				timeSyncFailReported = true;
			}
		}
    }
}

// Получить текущее время в формате unix timestamp c учетом часового пояса
// Возвращает время на момент вызова функции, с учетом периодических синхронизаций с сервером, учитывает TIME_ZONE
// Если возвращает 0 - время еще ни разу не было синхронизировано
uint32_t timeGetUnixTime() {
	if (timeInitialized) {
		// Время валидно
		// Текущее время = время сервера при синхронизации + время прошедшее с последней синхронизации 
		// (время прошедшее с последней синхронизации это текущее состояние millis - millis в момент синхронизации)
		// Деление на 1000 для перевода из мс в секунды
		uint32_t _timestamp = timeServer + (millis() - timeSyncMillis) / 1000;
		_timestamp += TIME_ZONE * 3600;	// Учесть часовой пояс
		return _timestamp;
	}
	else {
		// Время пока неизвестно
		return 0;
	}
}

// Получить текущее время: часы и минуты. С учетом периодических синхронизаций с сервером
// void timeGetHoursMinutes(uint8_t& hours, uint8_t& minutes) {
// 	uint32_t totalMinutes = timeGetUnixTime() / 60;
//     minutes = totalMinutes % 60;
// 	int8_t _hours = (totalMinutes / 60) % 24;
// 	if (_hours + TIME_ZONE < 0) {
// 		// Часовой пояс отрицательный, время после корректировки станет отрицательным
// 		hours = 24 + _hours + TIME_ZONE;
// 	}
// 	else {
// 		// Время не станет отрицательным после корректировки часовым поясом
//     	hours = _hours + TIME_ZONE;
// 	}
// }