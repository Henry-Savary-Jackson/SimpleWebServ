import { useContext } from "react"
import { FileTreeContext } from "../../providers/FileTreeProvider"
import { Button } from "react-bootstrap"
import { deleteFile, webroot } from "../../utils/RequestUtils"
import useFileTree from "../../hooks/useFileTree"
import useAlerts from "../../hooks/useAlerts"
import { AxiosError } from "axios"


export default function RemoveFileButton({ filePath }) {
    const { deleteFile: del } = useFileTree()
    const { addAlert } = useAlerts()
    const path_str = `${webroot}/${filePath.join("/")}`

    return <Button onClick={async (e) => {
        try {
            e.stopPropagation()
            await deleteFile(path_str);
            del(filePath)
        } catch (e) {
            if (e instanceof AxiosError) {
                addAlert(((e as AxiosError).response.data) as string, "ERROR")
                return
            }
            addAlert(e, "ERROR")

        }
    }}>X</Button>

}
