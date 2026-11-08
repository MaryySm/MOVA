import { useEffect, useRef, useState } from "react"
import type { WPage } from "../models/wearable"
import { KIDS_ACTIVITIES } from "../models/wearable"
import { useSharedDevice } from "./useSharedDevice"
import { SHARED_DEVICE_ID, type DeviceState } from "../models/sharedDevice"

const STANDBY_DELAY_MS = 15_000

export function useWearableController(onSOS: () => void, sosAck: boolean) {
  const [page, setPage] = useState<WPage>("home")

  const { state, status, busy, update, promptFollowUp, answerFollowUp, deliverQuery, answerQuery } = useSharedDevice()
  const [cachedContact, setCachedContact] = useState<DeviceState["emergencyContact"]>(() => {
    try { return JSON.parse(localStorage.getItem(`mova_contact_${SHARED_DEVICE_ID}`) || "null") } catch { return null }
  })
  useEffect(() => {
    if (!state) return
    setCachedContact(state.emergencyContact || null)
    localStorage.setItem(`mova_contact_${SHARED_DEVICE_ID}`, JSON.stringify(state.emergencyContact || null))
  }, [state?.emergencyContact])
  const acts = state?.tasks?.map(a => ({ id:a.id, label:a.title, icon:a.icon, time:a.scheduled_time.slice(0,5), color:"#34D399", done:a.done })) ?? KIDS_ACTIVITIES.map(a => ({ ...a, done: false }))
  const mood = state?.payload.mood ?? null
  const [pendingSOS, setPendingSOS] = useState(false)
  const sosActive = pendingSOS || (state?.payload.sos ?? false)
  const lastSOSAttempt = useRef(0)
  const previousSOS = useRef(false)
  const lastPromptAttempt = useRef(0)
  const [acknowledged, setAcknowledged] = useState(false)

  const [holding, setHolding] = useState(false)

  const [holdPct, setHoldPct] = useState(0)

  const holdRef = useRef<ReturnType<typeof setInterval> | null>(null)

  const [tick, setTick] = useState(0)
  const [serverOffset, setServerOffset] = useState(0)
  useEffect(() => {
    if (!pendingSOS || busy || Date.now() - lastSOSAttempt.current < 6000) return
    lastSOSAttempt.current = Date.now()
    void update({ sos: true }).then(saved => { if (saved) setPendingSOS(false) })
  }, [tick, pendingSOS, busy, update])
  const lastQueryAttempt = useRef(0)
  const query = state?.pendingQuery
  const pendingQuery = query && Date.parse(query.expires_at) > Date.now() + serverOffset ? query : null
  useEffect(() => {
    if (pendingQuery && !pendingQuery.delivered_at && !sosActive && !busy && Date.now() - lastQueryAttempt.current > 5000) {
      lastQueryAttempt.current = Date.now()
      void deliverQuery(pendingQuery.id)
    }
  }, [tick, pendingQuery, sosActive, busy, deliverQuery])

  useEffect(() => {
    const iv = setInterval(() => setTick((p) => p + 1), 1000)
    return () => clearInterval(iv)
  }, [])

  useEffect(() => {
    if (previousSOS.current && !sosActive && state) {
      setAcknowledged(true)
      setPage("home")
    }
    if (sosActive) setAcknowledged(false)
    previousSOS.current = sosActive
  }, [sosActive, state])

  useEffect(() => {
    if (sosAck && sosActive) void update({ sos: false })
  }, [sosAck, sosActive, update])

  useEffect(() => {
    if (state?.serverNow) setServerOffset(Date.parse(state.serverNow) - Date.now())
  }, [state?.serverNow])
  const followUp = state?.followUp ?? null
  const [standby, setStandby] = useState(false)
  const [lastActivity, setLastActivity] = useState(() => performance.now())
  const standbyPaused = !state || sosActive || !!pendingQuery || !!followUp?.askedAt || busy || holding
  const recordActivity = () => setLastActivity(performance.now())
  const wake = () => {
    setStandby(false)
    setPage("home")
    recordActivity()
  }
  useEffect(() => {
    if (standbyPaused) {
      setStandby(false)
      return
    }
    const timer = window.setTimeout(() => setStandby(true), STANDBY_DELAY_MS)
    return () => window.clearTimeout(timer)
  }, [lastActivity, standbyPaused])
  useEffect(() => {
    if (followUp?.dueAt && !followUp.askedAt && !sosActive && !pendingQuery && !busy &&
        Date.now() + serverOffset >= Date.parse(followUp.dueAt) && Date.now() - lastPromptAttempt.current > 5000) {
      lastPromptAttempt.current = Date.now()
      void promptFollowUp(followUp.id)
    }
  }, [tick, followUp, sosActive, pendingQuery, busy, serverOffset, promptFollowUp])
  const confirmEmotion = async (stillFeeling: boolean) => {
    if (followUp && await answerFollowUp(followUp.id, stillFeeling)) setPage("home")
  }

  const now = new Date()

  const hh = now.toLocaleTimeString("es", {
    hour: "2-digit",
    minute: "2-digit",
  })

  const dd = now.toLocaleDateString("es", {
    weekday: "long",
    day: "numeric",
    month: "long",
  })

  const pendingCount = acts.filter((a) => !a.done).length

  const completedCount = acts.length - pendingCount

  const activityPct = acts.length ? Math.round((completedCount / acts.length) * 100) : 0

  const progressGreen = `hsl(${105 + activityPct * 0.35} 58% ${
    activityPct < 45 ? 48 : 40
  }%)`

  const toggleAct = (id: string) => {
    const activity = acts.find(a => a.id === id)
    if (activity && state) void update({ activities: { [id]: !activity.done } })
  }

  const chooseMood = async (label: string) => {
    if (state && await update({ mood: label })) setPage("home")
  }

  const startHold = () => {
    if (sosActive || busy || !state || holding) return
    setHolding(true)
    let pct = 0
    holdRef.current = setInterval(() => {
      pct += 4
      setHoldPct(pct)
      if (pct >= 100) {
        clearInterval(holdRef.current!)
        setHolding(false)
        setHoldPct(0)
        setPendingSOS(true)
        setPage("sos")
        onSOS()
      }
    }, 100)
  }

  const cancelHold = () => {
    if (holdRef.current) clearInterval(holdRef.current)
    setHolding(false)
    setHoldPct(0)
  }

  useEffect(
    () => () => {
      if (holdRef.current) clearInterval(holdRef.current)
    },
    [],
  )

  return {
    standby: standby && !standbyPaused,
    recordActivity,
    wake,
    emergencyContact: cachedContact,
    sosSent: state?.payload.sos ?? false,
    pendingQuery,
    answerQuery,
    battery: state?.payload.battery ?? null,
    followUp: followUp?.askedAt ? followUp : null,
    confirmEmotion,
    status,
    busy,
    ready: state !== null,
    acknowledged,
    page,
    setPage,
    acts,
    mood,
    sosActive,
    holding,
    holdPct,
    hh,
    dd,
    pendingCount,
    activityPct,
    progressGreen,
    toggleAct,
    chooseMood,
    startHold,
    cancelHold,
  }
}
