import {
    initializeApp
  } from "https://www.gstatic.com/firebasejs/12.7.0/firebase-app.js";
  
  import {
    getDatabase,
    ref,
    onValue,
    set
  } from "https://www.gstatic.com/firebasejs/12.7.0/firebase-database.js";
  
  import {
    getAuth,
    signInAnonymously,
    onAuthStateChanged
  } from "https://www.gstatic.com/firebasejs/12.7.0/firebase-auth.js";
  
  // =====================================================
  // FIREBASE CONFIGURATION
  // =====================================================
  
  const firebaseConfig = {
    apiKey: "AIzaSyCmdlAD8VWAhfQH_sS7ACSviLWF3M8IGak",
    authDomain: "aizza-3d822.firebaseapp.com",
    databaseURL: "https://aizza-3d822-default-rtdb.firebaseio.com",
    projectId: "aizza-3d822",
    storageBucket: "aizza-3d822.firebasestorage.app",
    messagingSenderId: "715346081633",
    appId: "1:715346081633:web:fe86bcb069f53868ffb720",
    measurementId: "G-YPZRFYY9YY"
  };
  
  // =====================================================
  // INITIALIZE FIREBASE
  // =====================================================
  
  const app = initializeApp(firebaseConfig);
  const database = getDatabase(app);
  const auth = getAuth(app);
  
  const sensorRef = ref(database, "ESP32_Data");
  const led1ControlRef = ref(database, "LED_Control/LED1");
  const led2ControlRef = ref(database, "LED_Control/LED2");
  const led1StatusRef = ref(database, "LED_Status/LED1");
  const led2StatusRef = ref(database, "LED_Status/LED2");
  const motionRef = ref(database, "Motion_Status/detected");
  
  // =====================================================
  // VARIABLES
  // =====================================================
  
  let allReadings = [];
  let sensorChart = null;
  
  let manualLedStates = { 1: false, 2: false };
  let actualLedStates = { 1: false, 2: false };
  
  let motionDetected = false;
  let authReady = false;
  let monitoringInitialized = false;
  
  // =====================================================
  // DOM ELEMENTS
  // =====================================================
  
  const temperatureElement = document.getElementById("temperature");
  const humidityElement = document.getElementById("humidity");
  const connectionStatus = document.getElementById("connectionStatus");
  const historyTable = document.getElementById("historyTable");
  const graphDate = document.getElementById("graphDate");
  const historyDate = document.getElementById("historyDate");
  
  // =====================================================
  // FIREBASE AUTHENTICATION
  // =====================================================
  
  onAuthStateChanged(auth, (user) => {
    if (user) {
      authReady = true;
      console.log("[Firebase] Anonymous authentication successful.");
  
      connectionStatus.textContent = "Connected to Firebase";
      connectionStatus.style.color = "#547b61";
  
      initializeMonitoring();
    } else {
      authReady = false;
  
      signInAnonymously(auth).catch((error) => {
        console.error("[Firebase Auth Error]", error);
        connectionStatus.textContent = "Firebase authentication failed";
        connectionStatus.style.color = "#b94f76";
      });
    }
  });
  
  // =====================================================
  // INITIALIZE MONITORING
  // =====================================================
  
  function initializeMonitoring() {
    if (monitoringInitialized) return;
    monitoringInitialized = true;
  
    // SENSOR DATA
    onValue(sensorRef, (snapshot) => {
      const data = snapshot.val();
      allReadings = flattenReadings(data);
  
      connectionStatus.textContent = "Connected to Firebase";
      connectionStatus.style.color = "#547b61";
  
      if (allReadings.length > 0) {
        const latest = allReadings[allReadings.length - 1];
  
        temperatureElement.textContent = latest.temperature.toFixed(1);
        humidityElement.textContent = latest.humidity.toFixed(1);
  
        if (!graphDate.value) graphDate.value = latest.date;
        if (!historyDate.value) historyDate.value = latest.date;
  
        renderGraph();
        renderHistory();
      } else {
        temperatureElement.textContent = "--";
        humidityElement.textContent = "--";
        historyTable.innerHTML =
          '<tr><td colspan="3">No sensor records found.</td></tr>';
        renderGraph();
      }
    }, (error) => {
      console.error("[Sensor Firebase Error]", error);
      connectionStatus.textContent = "Firebase connection error";
      connectionStatus.style.color = "#b94f76";
    });
  
    // MANUAL LED SETTINGS
    onValue(led1ControlRef, (snapshot) => {
      manualLedStates[1] = snapshot.val() === true;
      updateLedDisplay(1);
    });
  
    onValue(led2ControlRef, (snapshot) => {
      manualLedStates[2] = snapshot.val() === true;
      updateLedDisplay(2);
    });
  
    // ACTUAL LED STATUS
    onValue(led1StatusRef, (snapshot) => {
      actualLedStates[1] = snapshot.val() === true;
      updateLedDisplay(1);
    });
  
    onValue(led2StatusRef, (snapshot) => {
      actualLedStates[2] = snapshot.val() === true;
      updateLedDisplay(2);
    });
  
    // PIR MOTION STATUS
    onValue(motionRef, (snapshot) => {
      motionDetected = snapshot.val() === true;
  
      const motionElement = document.getElementById("motionStatus");
      if (motionElement) {
        motionElement.textContent =
          motionDetected ? "MOTION DETECTED" : "NO MOTION";
  
        motionElement.className =
          "motion-status " +
          (motionDetected ? "motion-active" : "motion-inactive");
      }
    });
  }
  
  // =====================================================
  // FORMAT FIREBASE SENSOR DATA
  // =====================================================
  
  function flattenReadings(data) {
    const readings = [];
    if (!data) return readings;
  
    Object.entries(data).forEach(([date, times]) => {
      if (!times || typeof times !== "object") return;
  
      Object.entries(times).forEach(([time, value]) => {
        if (
          value &&
          typeof value.temperature === "number" &&
          typeof value.humidity === "number"
        ) {
          readings.push({
            date,
            time,
            temperature: value.temperature,
            humidity: value.humidity
          });
        }
      });
    });
  
    readings.sort((a, b) =>
      (a.date + " " + a.time).localeCompare(b.date + " " + b.time)
    );
  
    return readings;
  }
  
  // =====================================================
  // TEMPERATURE AND HUMIDITY GRAPH
  // =====================================================
  
  function renderGraph() {
    const canvas = document.getElementById("sensorChart");
    if (!canvas || typeof Chart === "undefined") return;
  
    const selectedDate = graphDate.value;
    const records = allReadings.filter(item => item.date === selectedDate);
  
    const labels = records.map(item => item.time);
    const temperatures = records.map(item => item.temperature);
    const humidities = records.map(item => item.humidity);
    const ctx = canvas.getContext("2d");
  
    if (sensorChart) sensorChart.destroy();
  
    sensorChart = new Chart(ctx, {
      type: "line",
      data: {
        labels,
        datasets: [
          {
            label: "Temperature (°C)",
            data: temperatures,
            borderColor: "#d86b91",
            backgroundColor: "rgba(216,107,145,0.14)",
            tension: 0.3
          },
          {
            label: "Humidity (%)",
            data: humidities,
            borderColor: "#9b83bd",
            backgroundColor: "rgba(155,131,189,0.14)",
            tension: 0.3
          }
        ]
      },
      options: {
        responsive: true,
        maintainAspectRatio: true,
        interaction: {
          intersect: false,
          mode: "index"
        },
        scales: {
          y: { beginAtZero: true },
          x: {
            ticks: {
              color: "#8e7d85"
            },
            grid: {
              color: "rgba(234,221,226,0.55)"
            }
          }
        },
        plugins: {
          legend: {
            labels: { color: "#40333a" }
          }
        }
      }
    });
  }
  
  // =====================================================
  // SENSOR HISTORY
  // =====================================================
  
  function renderHistory() {
    const selectedDate = historyDate.value;
    const records = allReadings.filter(item => item.date === selectedDate);
  
    if (records.length === 0) {
      historyTable.innerHTML =
        '<tr><td colspan="3">No records for this date.</td></tr>';
      return;
    }
  
    historyTable.innerHTML = records.slice().reverse().map(item => `
      <tr>
        <td>${item.time}</td>
        <td>${item.temperature.toFixed(1)}</td>
        <td>${item.humidity.toFixed(1)}</td>
      </tr>
    `).join("");
  }
  
  // =====================================================
  // DATE FILTERS
  // =====================================================
  
  graphDate.addEventListener("change", renderGraph);
  historyDate.addEventListener("change", renderHistory);
  
  // =====================================================
  // UPDATE LED DISPLAY
  // =====================================================
  
  function updateLedDisplay(ledNumber) {
    const actualState = actualLedStates[ledNumber];
    const manualState = manualLedStates[ledNumber];
  
    const status = document.getElementById(
      ledNumber === 1 ? "led1Status" : "led2Status"
    );
  
    const manualStatus = document.getElementById(
      ledNumber === 1 ? "led1Manual" : "led2Manual"
    );
  
    const button = document.getElementById(
      ledNumber === 1 ? "led1Button" : "led2Button"
    );
  
    if (!status || !manualStatus || !button) return;
  
    status.textContent = actualState ? "ON" : "OFF";
    status.className = "led-status " + (actualState ? "on" : "off");
  
    manualStatus.textContent =
      manualState ? "Manual Setting: ON" : "Manual Setting: OFF";
  
    button.textContent =
      manualState ? "Turn Manual OFF" : "Turn Manual ON";
  }
  
  // =====================================================
  // FIREBASE MANUAL LED CONTROL
  // =====================================================
  
  async function toggleLed(ledNumber) {
    const message = document.getElementById("ledMessage");
  
    if (!authReady) {
      message.textContent = "Connecting to Firebase. Please wait.";
      return;
    }
  
    if (ledNumber !== 1 && ledNumber !== 2) return;
  
    const button = document.getElementById(
      ledNumber === 1 ? "led1Button" : "led2Button"
    );
  
    button.disabled = true;
  
    try {
      const nextState = !manualLedStates[ledNumber];
      const controlRef = ref(database, `LED_Control/LED${ledNumber}`);
  
      await set(controlRef, nextState);
  
      message.textContent =
        `LED ${ledNumber} manual setting: ${nextState ? "ON" : "OFF"}.`;
  
      console.log(`[Firebase] LED ${ledNumber} manual setting: ${nextState}`);
    } catch (error) {
      console.error("[LED CONTROL ERROR]", error);
      message.textContent =
        "Unable to send LED command. Check Firebase connection.";
    } finally {
      button.disabled = false;
    }
  }
  
  // =====================================================
  // MAKE FUNCTION AVAILABLE TO HTML
  // =====================================================
  
  window.toggleLed = toggleLed;
  
  console.log("[SYSTEM] Aizza Activity 7 Monitoring System Loaded.");
  