import { Alert, Stack } from "react-bootstrap";
import useAlerts from "../hooks/useAlerts";
import { v4 } from "uuid";

export default function AlertsRenderer(){
    const {alerts} = useAlerts()
    return <Stack  className="align-items-center fixed-top" direction="vertical" gap={1}>
        {alerts.slice(0,5).map((a)=><Alert key={v4()} variant={a.type=== "ERROR"? "danger": "info"} dismissible>{a.message}</Alert>)}
    </Stack>

}
