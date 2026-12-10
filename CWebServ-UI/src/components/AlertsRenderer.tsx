import { Alert, Stack } from "react-bootstrap";
import useAlerts from "../hooks/useAlerts";

export default function AlertsRenderer() {
    const { alerts, removeAlert } = useAlerts()

    return <Stack className="align-items-center fixed-top" direction="vertical" gap={0}>
        {alerts.filter((a)=>a.show).slice(0, 5).map((a) => <Alert key={a.id} onTransitionEnd={(e) => {
            removeAlert(a.id)
        }} variant={a.type === "ERROR" ? "danger" : "info"} dismissible>{a.message}</Alert>)}
    </Stack>
}
