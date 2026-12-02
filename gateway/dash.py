import streamlit as st
import sqlite3
import pandas as pd
import time

st.set_page_config(page_title="Motor Digital Twin", layout="wide")
st.title("⚙️ IIoT Motor Digital Twin")

def get_data():
    conn = sqlite3.connect('tinyml_data.db')
    # Fetch the last 60 seconds of telemetry
    df = pd.read_sql_query("SELECT * FROM inferences ORDER BY id DESC LIMIT 60", conn)
    conn.close()
    return df.iloc[::-1]  # Reverse to chronological order

df = get_data()

if not df.empty:
    latest = df.iloc[-1]
    
    # Draw Top Metrics
    col1, col2, col3 = st.columns(3)
    state_color = "🟢" if latest['ml_class'] == "normal" else "🔴" if latest['ml_class'] == "anomaly" else "🟡"
    
    col1.metric("Current State", f"{state_color} {latest['ml_class'].upper()}")
    col2.metric("AI Confidence", f"{latest['confidence']*100:.1f}%")
    col3.metric("Vibration (RMS)", f"{latest['rms_vibration_mg']} mg")
    
    # Draw Live Chart
    st.line_chart(df.set_index('timestamp')[['rms_vibration_mg']])
else:
    st.info("Waiting for telemetry data from XIAO-VIB...")

# Wait 1 second, then tell the web server to refresh the page
time.sleep(1)
st.rerun()
