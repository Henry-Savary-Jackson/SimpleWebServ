import { useContext } from "react";
import { AlertsContext } from "../providers/AlertsProvider";


export default function useAlerts(){
    return useContext(AlertsContext);
}
