import { KIDS_MOODS } from "../../models/wearable"

export default function WearableStandby({ mood, time, onWake }: {
  mood: string | null
  time: string
  onWake: () => void
}) {
  const emoji = KIDS_MOODS.find(item => item.label === mood)?.emoji ??
    (mood === "Estresado" ? "😤" : null)
  return (
    <button type="button" aria-label={`Reposo: ${mood ?? "sin estado registrado"}, ${time}. Volver a Inicio`}
      onClick={onWake} className="absolute inset-0 grid w-full cursor-pointer place-items-center border-0 bg-transparent text-center">
      <span className="absolute top-3 inset-x-0 text-sm font-bold text-[#6B6B8F]">{time}</span>
      {emoji ? <span aria-hidden="true" className="mt-6 text-[172px] leading-none">{emoji}</span> :
        <span className="text-sm text-[#6B6B8F]">Sin estado registrado</span>}
    </button>
  )
}
