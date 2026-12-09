
import { initializeApp } from
  "https://www.gstatic.com/firebasejs/12.7.0/firebase-app.js";

import {
  getDatabase,
  ref,
  onValue,
  set
} from
  "https://www.gstatic.com/firebasejs/12.7.0/firebase-database.js";

import {
  getAuth,
  signInAnonymously,
  onAuthStateChanged
} from
  "https://www.gstatic.com/firebasejs/12.7.0/firebase-auth.js";

// =====================================================
// KATHERINE FIREBASE CONFIGURATION
// =====================================================

const firebaseConfig = {
  apiKey: "AIzaSyD4fQBHqGxOXbtpXe-BxHpEON9iOalgi3Y",
  authDomain: "kath-aca01.firebaseapp.com",
  databaseURL: "https://kath-aca01-default-rtdb.firebaseio.com",
  projectId: "kath-aca01",
  storageBucket: "kath-aca01.firebasestorage.app",
  messagingSenderId: "146367280763",
  appId: "1:146367280763:web:e6429e4874f629aeb714de",
  measurementId: "G-VZDHV4SN16"
};

// =====================================================
// INITIALIZE FIREBASE
// =====================================================

const firebaseApp = initializeApp(firebaseConfig);
const database = getDatabase(firebaseApp);
const auth = getAuth(firebaseApp);

// =====================================================
// VARIABLES
// =====================================================

let allSensorData = {};
let selectedGraphDate = "";
let selectedHistoryDate = "";
let sensorChart = null;
let listenersStarted = false;

let led1ManualState = false;
let led2ManualState = false;

let led1ActualState = false;
let led2ActualState = false;

// =====================================================
// ELEMENTS
// =====================================================

const statusElement =
  document.getElementById("firebaseStatus");

const currentTemperature =
  document.getElementById("currentTemperature");

const currentHumidity =
  document.getElementById("currentHumidity");

const graphDate =
  document.getElementById("graphDate");

const historyDate =
  document.getElementById("historyDate");

const historyBody =
  document.getElementById("historyTableBody");

const recordCount =
  document.getElementById("recordCount");

const toggleHistory =
  document.getElementById("toggleHistory");

const historyContent =
  document.getElementById("historyContent");

const motionStatus =
  document.getElementById("motionStatus");

const motionIndicator =
  document.getElementById("motionIndicator");

const motionDescription =
  document.getElementById("motionDescription");

// LED elements
const led1Button =
  document.getElementById("led1Button");

const led2Button =
  document.getElementById("led2Button");

const led1Status =
  document.getElementById("led1Status");

const led2Status =
  document.getElementById("led2Status");

// =====================================================
// FIREBASE STATUS
// =====================================================

function setStatus(message, connected) {
  if (!statusElement) return;

  statusElement.textContent =
    "Firebase Status: " + message;

  statusElement.classList.toggle(
    "status-connected",
    connected
  );

  statusElement.classList.toggle(
    "status-error",
    !connected
  );
}

// =====================================================
// NUMBER HELPERS
// =====================================================

function toNumber(value) {
  const number = Number(value);

  return Number.isFinite(number)
    ? number
    : null;
}

function formatNumber(value) {
  if (value === null || value === undefined) {
    return "--";
  }

  return Number(value).toFixed(1);
}

// =====================================================
// DATE LIST
// =====================================================

function getDateList(data) {
  return Object.keys(data || {})
    .filter(date =>
      data[date] &&
      typeof data[date] === "object"
    )
    .sort()
    .reverse();
}

// =====================================================
// GET LATEST SENSOR READING
// =====================================================

function getLatestReading(data) {
  let latest = null;

  const dates = Object.keys(data || {}).sort();

  for (const date of dates) {
    const times = Object.keys(data[date] || {}).sort();

    for (const time of times) {
      const reading = data[date][time];

      if (!reading || typeof reading !== "object") {
        continue;
      }

      const temperature = toNumber(reading.temperature);
      const humidity = toNumber(reading.humidity);

      if (temperature === null && humidity === null) {
        continue;
      }

      latest = {
        date,
        time,
        temperature,
        humidity
      };
    }
  }

  return latest;
}

// =====================================================
// POPULATE DATE SELECTORS
// =====================================================

function populateDateSelectors() {
  const dates = getDateList(allSensorData);

  function fillSelect(element, selected, emptyText) {
    if (!element) return "";

    element.innerHTML = "";

    if (dates.length === 0) {
      const option = document.createElement("option");
      option.value = "";
      option.textContent = emptyText;
      element.appendChild(option);
      return "";
    }

    dates.forEach(date => {
      const option = document.createElement("option");
      option.value = date;
      option.textContent = date;
      element.appendChild(option);
    });

    const chosen = dates.includes(selected)
      ? selected
      : dates[0];

    element.value = chosen;

    return chosen;
  }

  selectedGraphDate = fillSelect(
    graphDate,
    selectedGraphDate,
    "No dates available"
  );

  selectedHistoryDate = fillSelect(
    historyDate,
    selectedHistoryDate,
    "No dates available"
  );
}

// =====================================================
// UPDATE CURRENT VALUES
// =====================================================

function updateCurrentReading() {
  const latest = getLatestReading(allSensorData);

  if (!latest) {
    if (currentTemperature) {
      currentTemperature.textContent = "-- °C";
    }

    if (currentHumidity) {
      currentHumidity.textContent = "-- %";
    }

    return;
  }

  if (currentTemperature) {
    currentTemperature.textContent =
      formatNumber(latest.temperature) + " °C";
  }

  if (currentHumidity) {
    currentHumidity.textContent =
      formatNumber(latest.humidity) + " %";
  }
}

// =====================================================
// GET READINGS FOR SELECTED DATE
// =====================================================

function getReadingsForDate(date) {
  const result = [];

  if (!date) return result;

  const dayData = allSensorData[date];

  if (!dayData || typeof dayData !== "object") {
    return result;
  }

  Object.keys(dayData).sort().forEach(time => {
    const reading = dayData[time];

    if (!reading || typeof reading !== "object") {
      return;
    }

    const temperature = toNumber(reading.temperature);
    const humidity = toNumber(reading.humidity);

    if (temperature === null && humidity === null) {
      return;
    }

    result.push({
      time,
      temperature,
      humidity
    });
  });

  return result;
}

// =====================================================
// UPDATE CHART
// =====================================================

function updateChart() {
  if (typeof Chart === "undefined") {
    console.error("[CHART] Chart.js is not loaded.");
    return;
  }

  const canvas = document.getElementById("sensorChart");
  if (!canvas) return;

  const readings = getReadingsForDate(selectedGraphDate);

  const labels = readings.map(item => item.time);
  const temperatures = readings.map(item => item.temperature);
  const humidities = readings.map(item => item.humidity);

  if (sensorChart) {
    sensorChart.destroy();
    sensorChart = null;
  }

  sensorChart = new Chart(canvas, {
    type: "line",

    data: {
      labels,

      datasets: [
        {
          label: "Temperature (°C)",
          data: temperatures,
          yAxisID: "temperature",
          tension: 0.3,
          borderWidth: 3,
          pointRadius: 3,
          borderColor: "#ec4899",
          backgroundColor: "rgba(236,72,153,0.10)"
        },
        {
          label: "Humidity (%)",
          data: humidities,
          yAxisID: "humidity",
          tension: 0.3,
          borderWidth: 3,
          pointRadius: 3,
          borderColor: "#7c3aed",
          backgroundColor: "rgba(124,58,237,0.10)"
        }
      ]
    },

    options: {
      responsive: true,
      maintainAspectRatio: false,

      interaction: {
        mode: "index",
        intersect: false
      },

      scales: {
        temperature: {
          type: "linear",
          position: "left",
          title: {
            display: true,
            text: "Temperature (°C)"
          }
        },

        humidity: {
          type: "linear",
          position: "right",
          title: {
            display: true,
            text: "Humidity (%)"
          },
          grid: {
            drawOnChartArea: false
          }
        }
      }
    }
  });
}

// =====================================================
// UPDATE HISTORY TABLE
// =====================================================

function updateHistory() {
  if (!historyBody) return;

  const readings = getReadingsForDate(selectedHistoryDate);

  historyBody.innerHTML = "";

  if (recordCount) {
    recordCount.textContent =
      readings.length +
      (readings.length === 1 ? " record" : " records");
  }

  if (readings.length === 0) {
    const row = document.createElement("tr");
    const cell = document.createElement("td");

    cell.colSpan = 3;
    cell.textContent = "No sensor data available.";

    row.appendChild(cell);
    historyBody.appendChild(row);
    return;
  }

  readings.slice().reverse().forEach(reading => {
    const row = document.createElement("tr");

    const timeCell = document.createElement("td");
    const temperatureCell = document.createElement("td");
    const humidityCell = document.createElement("td");

    timeCell.textContent = reading.time;

    temperatureCell.textContent =
      formatNumber(reading.temperature) + " °C";

    humidityCell.textContent =
      formatNumber(reading.humidity) + " %";

    row.appendChild(timeCell);
    row.appendChild(temperatureCell);
    row.appendChild(humidityCell);

    historyBody.appendChild(row);
  });
}

// =====================================================
// UPDATE DASHBOARD
// =====================================================

function updateDashboard() {
  const dates = getDateList(allSensorData);

  if (dates.length === 0) {
    if (currentTemperature) {
      currentTemperature.textContent = "-- °C";
    }

    if (currentHumidity) {
      currentHumidity.textContent = "-- %";
    }

    if (historyBody) {
      historyBody.innerHTML =
        "<tr><td colspan='3'>No sensor data available.</td></tr>";
    }

    if (recordCount) {
      recordCount.textContent = "0 records";
    }

    updateChart();
    return;
  }

  populateDateSelectors();
  updateCurrentReading();
  updateChart();
  updateHistory();
}

// =====================================================
// LISTEN TO SENSOR DATA
// =====================================================

function listenToSensorData() {
  const dataRef = ref(database, "ESP32_Data");

  onValue(
    dataRef,

    snapshot => {
      allSensorData = snapshot.val() || {};

      updateDashboard();
      setStatus("Connected", true);

      console.log("[FIREBASE] Sensor data received.");
    },

    error => {
      console.error("[FIREBASE SENSOR ERROR]", error);
      setStatus("Database Read Error", false);
    }
  );
}

// =====================================================
// LISTEN TO PIR MOTION STATUS
// =====================================================

function listenToMotionStatus() {
  const motionRef = ref(
    database,
    "Motion_Status/detected"
  );

  onValue(
    motionRef,

    snapshot => {
      const detected = snapshot.val();

      if (
        typeof detected !== "boolean" ||
        !motionStatus ||
        !motionDescription ||
        !motionIndicator
      ) {
        if (motionStatus) {
          motionStatus.textContent = "WAITING FOR PIR";
          motionStatus.className = "motion-status inactive";
        }

        if (motionDescription) {
          motionDescription.textContent =
            "Waiting for ESP32 motion status.";
        }

        if (motionIndicator) {
          motionIndicator.className =
            "motion-indicator inactive";
        }

        return;
      }

      if (detected) {
        motionStatus.textContent = "MOTION DETECTED";
        motionDescription.textContent =
          "The PIR sensor detected movement.";

        motionStatus.className =
          "motion-status active";

        motionIndicator.className =
          "motion-indicator active";

      } else {
        motionStatus.textContent = "NO MOTION";
        motionDescription.textContent =
          "No movement detected by the PIR sensor.";

        motionStatus.className =
          "motion-status inactive";

        motionIndicator.className =
          "motion-indicator inactive";
      }

      console.log("[PIR STATUS]", detected);
    },

    error => {
      console.error("[PIR ERROR]", error);

      if (motionStatus) {
        motionStatus.textContent = "PIR CONNECTION ERROR";
      }
    }
  );
}

// =====================================================
// LED BUTTON DISPLAY
// =====================================================

function updateLEDButtons() {
  if (led1Button) {
    led1Button.textContent =
      led1ManualState
        ? "TURN OFF LED 1"
        : "TURN ON LED 1";
  }

  if (led2Button) {
    led2Button.textContent =
      led2ManualState
        ? "TURN OFF LED 2"
        : "TURN ON LED 2";
  }
}

// =====================================================
// LED ACTUAL STATUS DISPLAY
// =====================================================

function updateLEDStatusDisplay() {
  if (led1Status) {
    led1Status.textContent =
      led1ActualState ? "ON" : "OFF";

    led1Status.className =
      led1ActualState
        ? "led-status active"
        : "led-status inactive";
  }

  if (led2Status) {
    led2Status.textContent =
      led2ActualState ? "ON" : "OFF";

    led2Status.className =
      led2ActualState
        ? "led-status active"
        : "led-status inactive";
  }
}

// =====================================================
// MANUAL LED CONTROL
// =====================================================

async function controlLED(ledNumber, state) {
  try {
    const ledRef = ref(
      database,
      `LED_Control/LED${ledNumber}`
    );

    await set(ledRef, state);

    console.log(
      `[LED${ledNumber}] Manual command sent:`,
      state ? "ON" : "OFF"
    );

  } catch (error) {
    console.error(
      `[LED${ledNumber} CONTROL ERROR]`,
      error
    );

    alert(
      `Unable to control LED${ledNumber}. Check Firebase connection and database rules.`
    );
  }
}

// =====================================================
// LED BUTTON EVENTS
// =====================================================

if (led1Button) {
  led1Button.addEventListener("click", () => {
    controlLED(1, !led1ManualState);
  });
}

if (led2Button) {
  led2Button.addEventListener("click", () => {
    controlLED(2, !led2ManualState);
  });
}

// =====================================================
// LISTEN TO MANUAL LED SETTINGS
// =====================================================

function listenToLEDControls() {
  const led1Ref = ref(database, "LED_Control/LED1");
  const led2Ref = ref(database, "LED_Control/LED2");

  onValue(
    led1Ref,

    snapshot => {
      led1ManualState = snapshot.val() === true;
      updateLEDButtons();

      console.log(
        "[LED1 MANUAL SETTING]",
        led1ManualState
      );
    },

    error => {
      console.error("[LED1 CONTROL LISTENER]", error);
    }
  );

  onValue(
    led2Ref,

    snapshot => {
      led2ManualState = snapshot.val() === true;
      updateLEDButtons();

      console.log(
        "[LED2 MANUAL SETTING]",
        led2ManualState
      );
    },

    error => {
      console.error("[LED2 CONTROL LISTENER]", error);
    }
  );
}

// =====================================================
// LISTEN TO ACTUAL LED STATUS
// =====================================================

function listenToLEDStatus() {
  const led1Ref = ref(database, "LED_Status/LED1");
  const led2Ref = ref(database, "LED_Status/LED2");

  onValue(
    led1Ref,

    snapshot => {
      led1ActualState = snapshot.val() === true;
      updateLEDStatusDisplay();

      console.log(
        "[LED1 ACTUAL STATUS]",
        led1ActualState
      );
    },

    error => {
      console.error("[LED1 STATUS ERROR]", error);
    }
  );

  onValue(
    led2Ref,

    snapshot => {
      led2ActualState = snapshot.val() === true;
      updateLEDStatusDisplay();

      console.log(
        "[LED2 ACTUAL STATUS]",
        led2ActualState
      );
    },

    error => {
      console.error("[LED2 STATUS ERROR]", error);
    }
  );
}

// =====================================================
// GRAPH DATE CHANGE
// =====================================================

if (graphDate) {
  graphDate.addEventListener("change", function() {
    selectedGraphDate = this.value;
    updateChart();
  });
}

// =====================================================
// HISTORY DATE CHANGE
// =====================================================

if (historyDate) {
  historyDate.addEventListener("change", function() {
    selectedHistoryDate = this.value;
    updateHistory();
  });
}

// =====================================================
// SHOW / HIDE HISTORY
// =====================================================

if (toggleHistory && historyContent) {
  toggleHistory.addEventListener("click", function() {
    if (historyContent.classList.contains("hidden")) {
      historyContent.classList.remove("hidden");
      toggleHistory.textContent = "Hide History";
      updateHistory();
    } else {
      historyContent.classList.add("hidden");
      toggleHistory.textContent = "Show History";
    }
  });
}

// =====================================================
// FIREBASE AUTHENTICATION
// =====================================================

console.log("[FIREBASE] Connecting to Katherine Firebase...");

setStatus("Connecting...", false);

onAuthStateChanged(
  auth,

  user => {
    if (user) {
      console.log("[AUTH] Authenticated:", user.uid);

      if (!listenersStarted) {
        listenersStarted = true;

        listenToSensorData();
        listenToMotionStatus();

        listenToLEDControls();
        listenToLEDStatus();
      }

    } else {
      setStatus("Signing in anonymously...", false);

      signInAnonymously(auth)
        .then(() => {
          console.log("[AUTH] Anonymous sign-in successful.");
        })
        .catch(error => {
          console.error("[AUTH ERROR]", error);
          setStatus("Authentication Failed", false);
        });
    }
  },

  error => {
    console.error("[AUTH STATE ERROR]", error);
    setStatus("Authentication Error", false);
  }
);

console.log("[SYSTEM] Katherine Activity 7 dashboard loaded.");
