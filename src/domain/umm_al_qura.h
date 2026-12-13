#pragma once
#include "civil_calendar.h"
#include <array>
#include <algorithm>
#include <stdexcept>

namespace dayapp { namespace ummalqura {
// Month-length data from System.Globalization.UmAlQuraCalendar, 1318-1500 AH.
// https://learn.microsoft.com/dotnet/api/system.globalization.umalquracalendar
// Verified by tools/generate-umm-al-qura.ps1; no .NET dependency at runtime.
inline const std::array<unsigned short,183>& monthMasks() {
    static const std::array<unsigned short,183> masks{{
    0x2EA, // 1318 AH
    0x6E9, // 1319 AH
    0xED2, // 1320 AH
    0xEA4, // 1321 AH
    0xD4A, // 1322 AH
    0xA96, // 1323 AH
    0x536, // 1324 AH
    0xAB5, // 1325 AH
    0xDAA, // 1326 AH
    0xBA4, // 1327 AH
    0xB49, // 1328 AH
    0xA93, // 1329 AH
    0x52B, // 1330 AH
    0xA57, // 1331 AH
    0x4B6, // 1332 AH
    0xAB5, // 1333 AH
    0x5AA, // 1334 AH
    0xD55, // 1335 AH
    0xD2A, // 1336 AH
    0xA56, // 1337 AH
    0x4AE, // 1338 AH
    0x95D, // 1339 AH
    0x2EC, // 1340 AH
    0x6D5, // 1341 AH
    0x6AA, // 1342 AH
    0x555, // 1343 AH
    0x4AB, // 1344 AH
    0x95B, // 1345 AH
    0x2BA, // 1346 AH
    0x575, // 1347 AH
    0xBB2, // 1348 AH
    0x764, // 1349 AH
    0x749, // 1350 AH
    0x655, // 1351 AH
    0x2AB, // 1352 AH
    0x55B, // 1353 AH
    0xADA, // 1354 AH
    0x6D4, // 1355 AH
    0xEC9, // 1356 AH
    0xD92, // 1357 AH
    0xD25, // 1358 AH
    0xA4D, // 1359 AH
    0x2AD, // 1360 AH
    0x56D, // 1361 AH
    0xB6A, // 1362 AH
    0xB52, // 1363 AH
    0xAA5, // 1364 AH
    0xA4B, // 1365 AH
    0x497, // 1366 AH
    0x937, // 1367 AH
    0x2B6, // 1368 AH
    0x575, // 1369 AH
    0xD6A, // 1370 AH
    0xD52, // 1371 AH
    0xA96, // 1372 AH
    0x92D, // 1373 AH
    0x25D, // 1374 AH
    0x4DD, // 1375 AH
    0xADA, // 1376 AH
    0x5D4, // 1377 AH
    0xDA9, // 1378 AH
    0xD52, // 1379 AH
    0xAAA, // 1380 AH
    0x4D6, // 1381 AH
    0x9B6, // 1382 AH
    0x374, // 1383 AH
    0x769, // 1384 AH
    0x752, // 1385 AH
    0x6A5, // 1386 AH
    0x54B, // 1387 AH
    0xAAB, // 1388 AH
    0x55A, // 1389 AH
    0xAD5, // 1390 AH
    0xDD2, // 1391 AH
    0xDA4, // 1392 AH
    0xD49, // 1393 AH
    0xA95, // 1394 AH
    0x52D, // 1395 AH
    0xA5D, // 1396 AH
    0x55A, // 1397 AH
    0xAD5, // 1398 AH
    0x6AA, // 1399 AH
    0x695, // 1400 AH
    0x52B, // 1401 AH
    0xA57, // 1402 AH
    0x4AE, // 1403 AH
    0x976, // 1404 AH
    0x56C, // 1405 AH
    0xB55, // 1406 AH
    0xAAA, // 1407 AH
    0xA55, // 1408 AH
    0x4AD, // 1409 AH
    0x95D, // 1410 AH
    0x2DA, // 1411 AH
    0x5D9, // 1412 AH
    0xDB2, // 1413 AH
    0xBA4, // 1414 AH
    0xB4A, // 1415 AH
    0xA55, // 1416 AH
    0x2B5, // 1417 AH
    0x575, // 1418 AH
    0xB6A, // 1419 AH
    0xBD2, // 1420 AH
    0xBC4, // 1421 AH
    0xB89, // 1422 AH
    0xA95, // 1423 AH
    0x52D, // 1424 AH
    0x5AD, // 1425 AH
    0xB6A, // 1426 AH
    0x6D4, // 1427 AH
    0xDC9, // 1428 AH
    0xD92, // 1429 AH
    0xAA6, // 1430 AH
    0x956, // 1431 AH
    0x2AE, // 1432 AH
    0x56D, // 1433 AH
    0x36A, // 1434 AH
    0xB55, // 1435 AH
    0xAAA, // 1436 AH
    0x94D, // 1437 AH
    0x49D, // 1438 AH
    0x95D, // 1439 AH
    0x2BA, // 1440 AH
    0x5B5, // 1441 AH
    0x5AA, // 1442 AH
    0xD55, // 1443 AH
    0xA9A, // 1444 AH
    0x92E, // 1445 AH
    0x26E, // 1446 AH
    0x55D, // 1447 AH
    0xADA, // 1448 AH
    0x6D4, // 1449 AH
    0x6A5, // 1450 AH
    0x54B, // 1451 AH
    0xA97, // 1452 AH
    0x54E, // 1453 AH
    0xAAE, // 1454 AH
    0x5AC, // 1455 AH
    0xBA9, // 1456 AH
    0xD92, // 1457 AH
    0xB25, // 1458 AH
    0x64B, // 1459 AH
    0xCAB, // 1460 AH
    0x55A, // 1461 AH
    0xB55, // 1462 AH
    0x6D2, // 1463 AH
    0xEA5, // 1464 AH
    0xE4A, // 1465 AH
    0xA95, // 1466 AH
    0x52D, // 1467 AH
    0xAAD, // 1468 AH
    0x36C, // 1469 AH
    0x759, // 1470 AH
    0x6D2, // 1471 AH
    0x695, // 1472 AH
    0x52D, // 1473 AH
    0xA5B, // 1474 AH
    0x4BA, // 1475 AH
    0x9BA, // 1476 AH
    0x3B4, // 1477 AH
    0xB69, // 1478 AH
    0xB52, // 1479 AH
    0xAA6, // 1480 AH
    0x4B6, // 1481 AH
    0x96D, // 1482 AH
    0x2EC, // 1483 AH
    0x6D9, // 1484 AH
    0xEB2, // 1485 AH
    0xD54, // 1486 AH
    0xD2A, // 1487 AH
    0xA56, // 1488 AH
    0x4AE, // 1489 AH
    0x96D, // 1490 AH
    0xD6A, // 1491 AH
    0xB54, // 1492 AH
    0xB29, // 1493 AH
    0xA93, // 1494 AH
    0x52B, // 1495 AH
    0xA57, // 1496 AH
    0x536, // 1497 AH
    0xAB5, // 1498 AH
    0x6AA, // 1499 AH
    0xE93, // 1500 AH
    }};
    return masks;
}
inline const std::array<int,184>& yearStarts() {
    static const std::array<int,184> starts=[] {
        std::array<int,184> values{};values[0]=civil::gregorianDay({1900,4,30});
        for(int i=0;i<183;++i){int days=348;for(int m=0;m<12;++m)days+=(monthMasks()[i]>>m)&1;values[i+1]=values[i]+days;}
        return values;
    }();
    return starts;
}
inline bool supported(int day) {return day>=yearStarts().front()&&day<yearStarts().back();}
inline int monthDays(int year,int month) {
    if(year<1318||year>1500||month<1||month>12)throw std::invalid_argument("Umm al-Qura date is outside 1318-1500 AH.");
    return 29+((monthMasks()[year-1318]>>(month-1))&1);
}
inline int toDay(civil::Date date) {
    int count=monthDays(date.year,date.month);
    if(date.day<1||date.day>count)throw std::invalid_argument("Invalid Umm al-Qura day.");
    int day=yearStarts()[date.year-1318]+date.day-1;
    for(int m=1;m<date.month;++m)day+=monthDays(date.year,m);
    return day;
}
inline civil::Date fromDay(int day) {
    if(!supported(day))throw std::invalid_argument("Umm al-Qura dates are available from 1900-04-30 through 2077-11-16.");
    int index=static_cast<int>(std::upper_bound(yearStarts().begin(),yearStarts().end(),day)-yearStarts().begin())-1;
    int remaining=day-yearStarts()[index],month=1,year=index+1318;
    while(month<12&&remaining>=monthDays(year,month)){remaining-=monthDays(year,month);++month;}
    return {year,month,remaining+1};
}
inline std::wstring description(int day) {
    return supported(day)?civil::longDate(fromDay(day),true):L"Umm al-Qura unavailable for this date";
}
} }
